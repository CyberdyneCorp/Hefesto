// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SIMD.

#include "server/server.hpp"

#include <unistd.h>

#include <algorithm>
#include <array>
#include <bit>
#include <iterator>
#include <span>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>

namespace hefesto::simd {

namespace frames = sim::frames;

namespace {

// The vector frames of one send go through `batch` (flushed by the caller
// before anything that follows them), so a round of ~500 chunks is a few
// writes instead of one per chunk (M9 R10, PR #190).
struct VectorSink {
  FrameBatch& batch;
  SentVectors& sent;
  std::uint32_t count = 0;
  /// The run's final send (protocol 3): it holds every plot of the run, so a
  /// plot change within it is the next plot, not a stale stream.
  bool final_send = false;
};

// What the run has sent of one vector is kept by plot and name.
std::string sent_key(std::string_view plot, std::string_view name) {
  std::string key{plot};
  key += '\0';
  key += name;
  return key;
}

// One chunk of a vector: its frame header, then the values from the engine's
// arrays on a little-endian host (M9 R10 sim-bench: no ~40 MB frame bodies
// for a 1 000-node result; the values are gathered into the batch's reused
// buffer while the engine's arrays are valid), else an encoded body.
bool send_chunk(FrameBatch& out, const hefesto_engine_vector& vector, bool complex, std::size_t offset,
                std::size_t count) {
  const std::string_view name = vector.name != nullptr ? vector.name : "";
  const std::string_view type = vector.type != nullptr ? vector.type : "";
  const std::string_view plot = vector.plot != nullptr ? vector.plot : "";
  const std::span<const double> real{vector.real + offset, count};
  const std::span<const double> imag = complex ? std::span<const double>{vector.imag + offset, count}
                                               : std::span<const double>{};
  if constexpr (std::endian::native == std::endian::little) {
    const std::vector<std::byte> header =
        frames::encode_vec_header(name, type, plot, complex, vector.length, offset, count);
    const std::array<std::span<const std::byte>, 3> parts{header, std::as_bytes(real), std::as_bytes(imag)};
    return out.add(parts);
  } else {
    const std::vector<std::byte> body =
        frames::encode_vec_chunk(name, type, plot, complex, vector.length, offset, real, imag);
    const std::array<std::span<const std::byte>, 1> parts{body};
    return out.add(parts);
  }
}

// Voids what the run has sent so far (Q-SIM-33).
void reset_sent(VectorSink& sink, std::string_view plot) {
  if (!sink.sent.values.empty()) {
    const std::vector<std::byte> body = frames::encode(frames::VectorsReset{});
    const std::array<std::span<const std::byte>, 1> parts{body};
    (void)sink.batch.add(parts);  // after the chunks it voids, in order
  }
  sink.sent.values.clear();
  sink.sent.plot = plot;
}

// Whether what was sent before this vector is void (Q-SIM-33): a vector
// shorter than what was sent of it; while the run lasts, a vector of another
// plot than the streamed one; in the final send, a first plot that is not the
// streamed one (the final send then sends every plot whole, oldest first;
// protocol 3).
bool stale(const VectorSink& sink, std::string_view plot, const std::string& key, std::size_t length) {
  const auto known = sink.sent.values.find(key);
  if (known != sink.sent.values.end() && known->second > length) {
    return true;
  }
  return plot != sink.sent.plot && (!sink.final_send || sink.count == 1);
}

// Sends the points of one vector that its run has not sent yet, as chunks of
// at most kVectorChunkValues values; the first time, at least one chunk (an
// empty vector too). A stale send is voided first (`stale`).
void send_vector(void* user, const hefesto_engine_vector* vector) {
  auto& sink = *static_cast<VectorSink*>(user);
  ++sink.count;
  const std::string_view plot = vector->plot != nullptr ? vector->plot : "";
  const std::string key = sent_key(plot, vector->name != nullptr ? vector->name : "");
  if (stale(sink, plot, key, vector->length)) {
    reset_sent(sink, plot);
  }
  const auto [it, first] = sink.sent.values.try_emplace(key, 0);
  std::size_t offset = it->second;
  if (!first && offset == vector->length) {
    return;  // nothing new
  }
  const bool complex = vector->complex != 0 && vector->imag != nullptr;
  do {
    const std::size_t count = std::min(frames::kVectorChunkValues, vector->length - offset);
    (void)send_chunk(sink.batch, *vector, complex, offset, count);
    offset += count;
  } while (offset < vector->length);
  it->second = offset;
}

frames::State to_state(int state) {
  return state >= HEFESTO_ENGINE_IDLE && state <= HEFESTO_ENGINE_FAILED ? static_cast<frames::State>(state)
                                                                         : frames::State::failed;
}

}  // namespace

Server::Server(const hefesto_engine_api& api, FrameWriter& out, std::chrono::milliseconds heartbeat, bool live_data)
    : api_(api), out_(out), batch_(out), heartbeat_(heartbeat), live_data_(live_data) {}

Server::~Server() {
  if (engine_ != nullptr) {
    api_.destroy(engine_);
  }
}

// --- adapter callbacks (any thread) ------------------------------------------------

void Server::on_output(void* user, const char* text, std::size_t size, int is_error) {
  auto* server = static_cast<Server*>(user);
  // Held, not written (sim-bench sweep): the next frame of any kind, or the
  // heartbeat thread within kHeldOutputDelay, takes it along.
  server->out_.hold(frames::Output{is_error != 0 ? frames::Stream::error : frames::Stream::output,
                                   std::string{text != nullptr ? std::string_view{text, size} : std::string_view{}}});
}

void Server::on_progress(void* user, const char* status, std::size_t size, double point) {
  auto* server = static_cast<Server*>(user);
  const std::string_view text = status != nullptr ? std::string_view{status, size} : std::string_view{};
  server->out_.write(frames::Progress{std::string{text}, point});
  // Q-SIM-33: a transient's progress report: send what its vectors hold so
  // far while it goes on (one pending send at a time).
  if (text == "tran" && server->api_.stored_vectors != nullptr && !server->stream_pending_.exchange(true)) {
    server->post([server] { server->send_stored_vectors(); });
  }
}

void Server::on_state(void* user, int state) {
  auto* server = static_cast<Server*>(user);
  switch (state) {
    case HEFESTO_ENGINE_LOADED:
    case HEFESTO_ENGINE_PAUSED:
      server->post([server, state] { server->finish_run(state); });
      break;
    case HEFESTO_ENGINE_FAILED:
      server->post([server] { server->fault(); });
      break;
    default:
      server->out_.write(frames::StateChange{to_state(state)});
      break;
  }
}

void Server::on_data(void* user, const hefesto_engine_value* values, std::size_t count) {
  auto* server = static_cast<Server*>(user);
  {
    const auto now = std::chrono::steady_clock::now();
    std::lock_guard lock{server->data_mutex_};
    if (now - server->last_data_ < kDataInterval) {
      return;
    }
    server->last_data_ = now;
  }
  frames::Data data;
  for (std::size_t i = 0; i < count; ++i) {
    data.values.push_back(frames::DataValue{values[i].name != nullptr ? values[i].name : "", values[i].value});
    if (data.values.size() == frames::kMaxDataValues) {
      server->out_.write(data);
      data.values.clear();
    }
  }
  if (!data.values.empty()) {
    server->out_.write(data);
  }
}

// --- threads ---------------------------------------------------------------------------

void Server::post(Task task) {
  {
    std::lock_guard lock{mutex_};
    tasks_.push_back(std::move(task));
  }
  wake_.notify_all();
}

void Server::engine_loop() {
  for (;;) {
    Task task;
    {
      std::unique_lock lock{mutex_};
      wake_.wait(lock, [this] { return stopping_ || !tasks_.empty(); });
      if (tasks_.empty()) {
        return;  // stopping, and every queued request was served
      }
      task = std::move(tasks_.front());
      tasks_.pop_front();
    }
    task();
  }
}

// A beat every heartbeat_; in between, every kHeldOutputDelay, the job-log
// lines held since the last frame are written unless a write is under way
// (try_flush). A blocking flush here queued behind the engine thread's
// vector writes and the beat that followed queued again, so a large result
// on a slow host (TSan CI) missed the heartbeat timeout.
void Server::heartbeat_loop() {
  using Clock = std::chrono::steady_clock;
  std::uint64_t sequence = 0;
  Clock::time_point next_beat = Clock::now() + heartbeat_;
  const std::chrono::milliseconds tick = std::min(heartbeat_, kHeldOutputDelay);
  std::unique_lock lock{mutex_};
  while (!wake_.wait_for(lock, tick, [this] { return stopping_; })) {
    lock.unlock();
    if (Clock::now() >= next_beat) {
      out_.write(frames::Beat{++sequence});
      next_beat = Clock::now() + heartbeat_;
    } else {
      (void)out_.try_flush();  // never waits behind the engine thread's writes: the next beat must not
    }
    lock.lock();
  }
}

int Server::run(int in_fd, const std::vector<std::string>& notes) {
  const hefesto_engine_callbacks callbacks{this, on_output, on_progress, on_state, live_data_ ? on_data : nullptr};
  engine_ = api_.create(&callbacks);
  if (engine_ == nullptr) {
    out_.write(frames::Output{frames::Stream::error, "the simulation engine could not be initialised"});
    return kExitStartup;
  }
  out_.write(frames::Hello{frames::kProtocolVersion, api_.engine_version != nullptr ? api_.engine_version : ""});
  for (const std::string& note : notes) {
    out_.write(frames::Output{frames::Stream::output, note});
  }
  std::thread engine_thread{[this] { engine_loop(); }};
  std::thread heartbeat_thread{[this] { heartbeat_loop(); }};

  int status = kExitOk;
  std::vector<std::byte> body;
  std::string detail;
  for (;;) {
    const ReadResult result = read_frame(in_fd, body, detail);
    if (result == ReadResult::error) {
      out_.write(frames::Output{frames::Stream::error, "hefesto-simd: " + detail});
      status = kExitProtocol;
      break;
    }
    if (result == ReadResult::end || !dispatch(body)) {
      break;  // end of input, or quit
    }
  }
  {
    std::lock_guard lock{mutex_};
    stopping_ = true;
  }
  wake_.notify_all();
  engine_thread.join();
  heartbeat_thread.join();
  (void)out_.flush();
  return status;
}

// False ends the server (quit); a protocol error ends the process.
bool Server::dispatch(const std::vector<std::byte>& body) {
  frames::Decoded decoded = frames::decode(body);
  if (decoded.error != frames::Error::none) {
    out_.write(frames::Output{frames::Stream::error, "hefesto-simd: " + decoded.detail});
    _exit(kExitProtocol);
  }
  if (auto* load = std::get_if<frames::Load>(&*decoded.message)) {
    post([this, chunk = std::move(*load)]() mutable { handle_load(std::move(chunk)); });
    return true;
  }
  const auto* cmd = std::get_if<frames::Cmd>(&*decoded.message);
  if (cmd == nullptr) {
    out_.write(frames::Output{frames::Stream::error, "hefesto-simd: unexpected frame from the core"});
    _exit(kExitProtocol);
  }
  if (cmd->command == frames::Command::quit) {
    post([this] { reply(static_cast<std::uint8_t>(frames::Command::quit), HEFESTO_ENGINE_OK); });
    return false;
  }
  post([this, command = cmd->command] { handle_command(command); });
  return true;
}

// --- engine thread -----------------------------------------------------------------------

void Server::clear_if_loaded() {
  if (loaded_) {
    const int status = api_.clear(engine_);
    if (status == HEFESTO_ENGINE_FAULT) {
      fault();
    }
    loaded_ = false;
  }
}

void Server::handle_load(frames::Load chunk) {
  if ((chunk.flags & frames::kLoadFirst) != 0) {
    clear_if_loaded();
    chunk.init_commands.push_back("setseed " + std::to_string(chunk.seed));
    for (const std::string& line : chunk.init_commands) {
      const int status = api_.command(engine_, line.c_str());
      if (status != HEFESTO_ENGINE_OK) {
        loading_ = false;
        reply(frames::kRequestLoad, status);
        return;
      }
    }
    pending_lines_.clear();
    loading_ = true;
  }
  if (!loading_) {
    return;  // the rest of a deck whose first part failed (its reply was sent)
  }
  std::move(chunk.lines.begin(), chunk.lines.end(), std::back_inserter(pending_lines_));
  if ((chunk.flags & frames::kLoadLast) == 0) {
    return;
  }
  std::vector<const char*> lines;
  lines.reserve(pending_lines_.size());
  for (const std::string& line : pending_lines_) {
    lines.push_back(line.c_str());
  }
  const int status = api_.load(engine_, lines.data(), lines.size());
  loading_ = false;
  loaded_ = true;  // even a failed load may leave a circuit behind: clear it next time
  pending_lines_.clear();
  reply(frames::kRequestLoad, status);
}

void Server::handle_command(frames::Command command) {
  int status = HEFESTO_ENGINE_ERROR;
  switch (command) {
    case frames::Command::run: status = api_.run(engine_); break;
    case frames::Command::pause: status = api_.pause(engine_); break;
    case frames::Command::resume: status = api_.resume(engine_); break;
    case frames::Command::cancel: status = api_.cancel(engine_); break;
    case frames::Command::reset:
      loaded_ = true;
      clear_if_loaded();
      status = HEFESTO_ENGINE_OK;
      break;
    case frames::Command::quit: status = HEFESTO_ENGINE_OK; break;
  }
  reply(static_cast<std::uint8_t>(command), status);
}

void Server::reply(std::uint8_t request, int status) {
  const bool ok = status == HEFESTO_ENGINE_OK;
  std::string message;
  if (!ok) {
    const char* error = api_.last_error(engine_);
    message = error != nullptr && *error != '\0' ? error : (status == HEFESTO_ENGINE_BUSY ? "engine busy" : "failed");
  }
  out_.write(frames::Reply{request, ok, std::move(message)});
  if (status == HEFESTO_ENGINE_FAULT) {
    fault();
  }
}

void Server::finish_run(int state) {
  send_vectors();
  out_.write(frames::StateChange{to_state(state)});
}

// The rest of the run's vectors, then vectors_done; the next run starts afresh.
void Server::send_vectors() {
  VectorSink sink{batch_, sent_};
  sink.final_send = true;
  const int status = api_.vectors(engine_, &sink, send_vector);
  (void)batch_.flush();
  if (status == HEFESTO_ENGINE_FAULT) {
    fault();
  }
  out_.write(frames::VectorsDone{sink.count});
  sent_ = SentVectors{};
}

// Q-SIM-33: the points the running analysis has stored so far, not yet sent.
void Server::send_stored_vectors() {
  stream_pending_.store(false);
  VectorSink sink{batch_, sent_};
  const int status = api_.stored_vectors(engine_, &sink, send_vector);
  (void)batch_.flush();
  if (status == HEFESTO_ENGINE_FAULT) {
    fault();
  }
}

// A faulted engine is never reused (D-25 (a)): report and exit; the core
// replaces the worker.
void Server::fault() {
  out_.write(frames::StateChange{frames::State::failed});
  _exit(kExitFault);
}

}  // namespace hefesto::simd
