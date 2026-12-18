// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The installations sheet, the launch sheet and the consent dialog
// (digital_flow_launch_model.hpp). Owner: SHELL.

#include "hefesto/shell/digital_flow_launch_model.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <memory>
#include <string_view>
#include <utility>

namespace hefesto::shell::digital {

namespace {

bool has_error(const std::vector<Finding>& findings) {
  return std::any_of(findings.begin(), findings.end(), [](const Finding& f) { return f.severity == Severity::error; });
}

std::string install_state(const Installation& i) {
  if (!i.usable) return "■ unusable";
  if (i.version.empty()) return "◆ version unknown";
  return i.tested ? "● tested" : "▲ untested";
}

/// A word of the argument vector as the sheet shows it: plain, or in single quotes.
std::string shown_word(const std::string& word) {
  const bool plain = !word.empty() && std::all_of(word.begin(), word.end(), [](unsigned char c) {
    return std::isalnum(c) != 0 || std::string_view{"-_./:=+,@%"}.find(static_cast<char>(c)) != std::string_view::npos;
  });
  if (plain) return word;
  std::string out = "'";
  for (const char c : word) out += c == '\'' ? std::string{"'\\''"} : std::string(1, c);
  return out + "'";
}

}  // namespace

std::string install_mode_text(InstallMode mode) {
  switch (mode) {
    case InstallMode::nix:
      return "nix";
    case InstallMode::container:
      return "container";
    case InstallMode::native:
      break;
  }
  return "native";
}

std::string argv_line(const std::vector<std::string>& argv) {
  std::string out;
  for (const std::string& w : argv) out += (out.empty() ? "" : " ") + shown_word(w);
  return out;
}

// --- installations sheet -----------------------------------------------------------------------

DigitalFlowInstallationsModel::DigitalFlowInstallationsModel(FlowRunService& service, DigitalJobHost& host)
    : service_(service), host_(host) {}

DigitalFlowInstallationsModel::~DigitalFlowInstallationsModel() {
  if (checking_) {
    (void)host_.request_cancel();
    host_.wait();
  }
}

void DigitalFlowInstallationsModel::refresh() { installs_ = service_.installations(); }

std::vector<InstallationRow> DigitalFlowInstallationsModel::rows() const {
  std::vector<InstallationRow> out;
  for (const Installation& i : installs_) {
    const bool busy = checking_ == i.id;
    out.push_back(InstallationRow{i.id, install_mode_text(i.mode), i.location,
                                  busy ? "checking…" : (i.version.empty() ? "unknown" : i.version),
                                  install_state(i), selected_ == i.id});
  }
  return out;
}

void DigitalFlowInstallationsModel::select(const std::string& id) { selected_ = id; }

const Installation* DigitalFlowInstallationsModel::selected() const {
  if (!selected_) return nullptr;
  const auto it = std::find_if(installs_.begin(), installs_.end(), [this](const Installation& i) { return i.id == *selected_; });
  return it == installs_.end() ? nullptr : &*it;
}

std::vector<std::string> DigitalFlowInstallationsModel::finding_lines() const {
  std::vector<std::string> out;
  if (const Installation* i = selected()) {
    for (const Finding& f : i->findings) out.push_back(finding_line(f));
  }
  return out;
}

bool DigitalFlowInstallationsModel::check_version() {
  const Installation* i = selected();
  if (i == nullptr || host_.busy()) return false;
  const std::string id = i->id;
  auto pending = std::make_shared<std::optional<Installation>>();
  pending_ = pending;
  checking_ = id;
  FlowRunService& service = service_;
  return host_.start(
      "Checking " + id,
      [&service, id, pending](const ProgressSink& progress, const std::atomic<bool>&) {
        progress(Progress{"librelane --bare-version", 0, 0});
        *pending = service.query_version(id);
      },
      {},
      [this, pending](bool cancelled) {
        checking_.reset();
        if (cancelled || !pending->has_value()) return;
        const Installation& got = **pending;
        for (Installation& install : installs_) {
          if (install.id == got.id) install = got;
        }
      });
}

// --- launch sheet ------------------------------------------------------------------------------

void DigitalFlowLaunchModel::open(const std::string& design_dir, const std::string& config_file) {
  request_ = LaunchRequest{};
  request_.design_dir = design_dir;
  request_.config_file = config_file;
  installs_ = service_.installations();
  pdks_ = service_.pdks();
  phase_ = LaunchPhase::editing;
  started_.reset();
  start_findings_.clear();
  const auto usable = std::find_if(installs_.begin(), installs_.end(), [](const Installation& i) { return i.usable; });
  if (usable != installs_.end()) request_.installation = usable->id;
  const auto pdk = std::find_if(pdks_.begin(), pdks_.end(), [](const PdkOption& p) { return p.enabled; });
  if (pdk != pdks_.end()) {
    request_.pdk = pdk->pdk;
    request_.scl = pdk->scls.empty() ? std::string{} : pdk->scls.front();
  }
  steps_ = request_.installation.empty() ? std::vector<std::string>{} : service_.steps(request_.installation);
  update_preview();
}

std::vector<std::string> DigitalFlowLaunchModel::scls() const {
  const auto it = std::find_if(pdks_.begin(), pdks_.end(), [this](const PdkOption& p) { return p.pdk == request_.pdk; });
  return it == pdks_.end() ? std::vector<std::string>{} : it->scls;
}

const Installation* DigitalFlowLaunchModel::installation() const {
  const auto it = std::find_if(installs_.begin(), installs_.end(),
                               [this](const Installation& i) { return i.id == request_.installation; });
  return it == installs_.end() ? nullptr : &*it;
}

bool DigitalFlowLaunchModel::set_installation(const std::string& id) {
  const auto it = std::find_if(installs_.begin(), installs_.end(), [&id](const Installation& i) { return i.id == id; });
  if (it == installs_.end()) return false;
  request_.installation = id;
  steps_ = service_.steps(id);
  request_.from_step.clear();
  request_.to_step.clear();
  update_preview();
  return true;
}

bool DigitalFlowLaunchModel::set_pdk(const std::string& pdk) {
  const auto it = std::find_if(pdks_.begin(), pdks_.end(), [&pdk](const PdkOption& p) { return p.pdk == pdk; });
  if (it == pdks_.end()) return false;
  request_.pdk = pdk;
  request_.scl = it->scls.empty() ? std::string{} : it->scls.front();
  update_preview();
  return true;
}

bool DigitalFlowLaunchModel::set_scl(const std::string& scl) {
  const std::vector<std::string> all = scls();
  if (std::find(all.begin(), all.end(), scl) == all.end()) return false;
  request_.scl = scl;
  update_preview();
  return true;
}

bool DigitalFlowLaunchModel::set_step_range(const std::string& from, const std::string& to) {
  const auto index = [this](const std::string& id) { return std::find(steps_.begin(), steps_.end(), id) - steps_.begin(); };
  const auto n = static_cast<std::ptrdiff_t>(steps_.size());
  const std::ptrdiff_t f = from.empty() ? 0 : index(from);
  const std::ptrdiff_t t = to.empty() ? n - 1 : index(to);
  if (f >= n || (!to.empty() && t >= n) || (!from.empty() && !to.empty() && f > t)) return false;
  request_.from_step = from;
  request_.to_step = to;
  update_preview();
  return true;
}

bool DigitalFlowLaunchModel::set_jobs(const std::string& text) {
  if (text.empty()) {
    request_.jobs = 0;
    update_preview();
    return true;
  }
  if (text.size() > 4 || !std::all_of(text.begin(), text.end(), [](unsigned char c) { return std::isdigit(c) != 0; })) {
    return false;
  }
  const int jobs = std::stoi(text);
  if (jobs <= 0) return false;
  request_.jobs = jobs;
  update_preview();
  return true;
}

void DigitalFlowLaunchModel::set_resume(const std::string& tag) {
  request_.resume_tag = tag;
  update_preview();
}

void DigitalFlowLaunchModel::update_preview() {
  preview_ = request_.installation.empty() ? LaunchPreview{} : service_.preview(request_);
  if (request_.installation.empty()) {
    preview_.findings.push_back(Finding{"DIGITAL-RUN-002", Severity::error, "Register a LibreLane installation first."});
  }
}

std::vector<std::string> DigitalFlowLaunchModel::finding_lines() const {
  std::vector<std::string> out;
  for (const Finding& f : preview_.findings) out.push_back(finding_line(f));
  for (const Finding& f : start_findings_) out.push_back(finding_line(f));
  return out;
}

bool DigitalFlowLaunchModel::can_run() const {
  const Installation* i = installation();
  return phase_ != LaunchPhase::started && phase_ != LaunchPhase::starting && i != nullptr && i->usable && !preview_.argv.empty() &&
         !has_error(preview_.findings);
}

// --- run, warning, consent ---------------------------------------------------------------------

LaunchPhase DigitalFlowLaunchModel::run() {
  if (!can_run()) return phase_;
  const Installation* i = installation();
  if (!i->tested && !i->untested_confirmed) return phase_ = LaunchPhase::untested_warning;
  return consent_or_start();
}

std::string DigitalFlowLaunchModel::untested_text() const {
  const Installation* i = installation();
  if (i == nullptr) return {};
  std::string tested;
  for (const std::string& v : service_.tested_versions()) tested += (tested.empty() ? "" : ", ") + v;
  return "▲ DIGITAL-RUN-003 LibreLane " + i->version + " is not a tested version (tested: " + tested +
         "). Results may differ from the documented run folder. Run anyway?";
}

LaunchPhase DigitalFlowLaunchModel::confirm_untested() {
  if (phase_ != LaunchPhase::untested_warning) return phase_;
  const Installation* i = installation();
  service_.confirm_untested(i->id, i->version);
  for (Installation& each : installs_) {
    if (each.id == i->id) each.untested_confirmed = true;
  }
  return consent_or_start();
}

LaunchPhase DigitalFlowLaunchModel::consent_or_start() {
  if (service_.has_consent(request_)) return start();
  facts_ = service_.consent_facts(request_);
  return phase_ = LaunchPhase::consent;
}

std::optional<ConsentDialog> DigitalFlowLaunchModel::consent_dialog() const {
  if (phase_ != LaunchPhase::consent || !facts_) return std::nullopt;
  const std::size_t slash = facts_->design_dir.find_last_of('/');
  ConsentDialog d;
  d.title = "Run LibreLane on " + facts_->design_dir.substr(slash == std::string::npos ? 0 : slash + 1) + "?";
  d.facts = {"Executable: " + facts_->executable, "Version: " + facts_->version, "Design: " + facts_->design_dir,
             "Command: " + argv_line(facts_->argv)};
  for (const std::string& m : facts_->mounts) d.facts.push_back("Mounted in the container: " + m);
  d.statement = "The flow runs third-party programs and the design's own scripts with your permissions";
  d.statement += facts_->may_download ? ", and may access the network to download software." : ".";
  d.statement += " You are asked once for this LibreLane version and design folder.";
  d.accept = "Run";
  d.decline = "Cancel";
  return d;
}

LaunchPhase DigitalFlowLaunchModel::accept_consent() {
  if (phase_ != LaunchPhase::consent) return phase_;
  service_.record_consent(request_);
  return start();
}

void DigitalFlowLaunchModel::decline() {
  if (phase_ == LaunchPhase::untested_warning || phase_ == LaunchPhase::consent) phase_ = LaunchPhase::editing;
  facts_.reset();
}

DigitalFlowLaunchModel::~DigitalFlowLaunchModel() {
  if (host_ != nullptr && phase_ == LaunchPhase::starting) host_->wait();  // the start itself is not cancelled
}

LaunchPhase DigitalFlowLaunchModel::start() {
  facts_.reset();
  start_findings_.clear();
  if (host_ == nullptr) {
    std::vector<Finding> findings;
    std::optional<RunHandle> handle = service_.start(request_, findings);
    started(std::move(handle), std::move(findings));
    return phase_;
  }
  struct Result {
    std::optional<RunHandle> handle;
    std::vector<Finding> findings;
  };
  auto result = std::make_shared<Result>();
  FlowRunService& service = service_;
  const LaunchRequest request = request_;
  const bool queued = host_->start(
      "Starting LibreLane",
      [&service, request, result](const ProgressSink&, const std::atomic<bool>&) {
        result->handle = service.start(request, result->findings);
      },
      {}, [this, result](bool) { started(std::move(result->handle), std::move(result->findings)); });
  if (!queued) {
    started(std::nullopt, {Finding{"DIGITAL-RUN-006", Severity::error, "Another job is running; try again."}});
    return phase_;
  }
  return phase_ = LaunchPhase::starting;
}

void DigitalFlowLaunchModel::started(std::optional<RunHandle> handle, std::vector<Finding> findings) {
  started_ = std::move(handle);
  start_findings_ = std::move(findings);
  phase_ = started_ ? LaunchPhase::started : LaunchPhase::refused;
}

}  // namespace hefesto::shell::digital
