// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// CryptoKit bridge of hefesto::platform_crypto on macOS (Q-TAPEOUT-154,
// m13-operations design D4). C entry points for signature_cryptokit.cpp; no
// Swift type crosses the boundary. Buffers are read in place, never copied.

import CryptoKit
import Foundation

private func bytes(_ pointer: UnsafePointer<UInt8>?, _ count: Int) -> UnsafeRawBufferPointer {
    guard let pointer, count > 0 else { return UnsafeRawBufferPointer(start: nil, count: 0) }
    return UnsafeRawBufferPointer(start: pointer, count: count)
}

private func store(_ digest: SHA256.Digest, _ out: UnsafeMutablePointer<UInt8>) {
    digest.withUnsafeBytes { raw in
        UnsafeMutableRawBufferPointer(start: out, count: 32).copyMemory(from: raw)
    }
}

/// 1 when `signature` (64 bytes) is a valid Ed25519 signature of `message`
/// under `publicKey` (32 bytes), else 0.
@_cdecl("hefesto_ck_verify_ed25519")
public func hefestoCkVerifyEd25519(
    _ publicKey: UnsafePointer<UInt8>, _ message: UnsafePointer<UInt8>?, _ messageCount: Int,
    _ signature: UnsafePointer<UInt8>
) -> Int32 {
    guard let key = try? Curve25519.Signing.PublicKey(rawRepresentation: bytes(publicKey, 32)) else {
        return 0
    }
    return key.isValidSignature(bytes(signature, 64), for: bytes(message, messageCount)) ? 1 : 0
}

/// SHA-256 of `count` bytes at `data`, written to `out` (32 bytes).
@_cdecl("hefesto_ck_sha256")
public func hefestoCkSha256(
    _ data: UnsafePointer<UInt8>?, _ count: Int, _ out: UnsafeMutablePointer<UInt8>
) {
    store(SHA256.hash(data: bytes(data, count)), out)
}

private final class HashState {
    var hasher = SHA256()
}

/// A new incremental hasher; released with hefesto_ck_sha256_free.
@_cdecl("hefesto_ck_sha256_new")
public func hefestoCkSha256New() -> UnsafeMutableRawPointer {
    Unmanaged.passRetained(HashState()).toOpaque()
}

@_cdecl("hefesto_ck_sha256_update")
public func hefestoCkSha256Update(
    _ handle: UnsafeMutableRawPointer, _ data: UnsafePointer<UInt8>?, _ count: Int
) {
    let state = Unmanaged<HashState>.fromOpaque(handle).takeUnretainedValue()
    state.hasher.update(bufferPointer: bytes(data, count))
}

/// Writes the digest to `out` (32 bytes) and starts a new digest.
@_cdecl("hefesto_ck_sha256_finish")
public func hefestoCkSha256Finish(_ handle: UnsafeMutableRawPointer, _ out: UnsafeMutablePointer<UInt8>) {
    let state = Unmanaged<HashState>.fromOpaque(handle).takeUnretainedValue()
    store(state.hasher.finalize(), out)
    state.hasher = SHA256()
}

@_cdecl("hefesto_ck_sha256_free")
public func hefestoCkSha256Free(_ handle: UnsafeMutableRawPointer) {
    Unmanaged<HashState>.fromOpaque(handle).release()
}
