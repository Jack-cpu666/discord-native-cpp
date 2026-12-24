// Real Discord Remote Auth v2 (QR Code Login) via WinHTTP WebSocket + Windows BCrypt RSA-2048.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <vector>

#include "debug.hpp"
#include "json.hpp"
#include "qr_code.hpp"
#include "remote_auth.hpp"

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")

namespace discord {
namespace {

static const char kB64Table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string Base64Encode(const uint8_t* data, size_t len) {
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (size_t i = 0; i < len; i += 3) {
        uint32_t v = static_cast<uint32_t>(data[i]) << 16;
        if (i + 1 < len) v |= static_cast<uint32_t>(data[i + 1]) << 8;
        if (i + 2 < len) v |= static_cast<uint32_t>(data[i + 2]);
        out.push_back(kB64Table[(v >> 18) & 0x3F]);
        out.push_back(kB64Table[(v >> 12) & 0x3F]);
        out.push_back((i + 1 < len) ? kB64Table[(v >> 6) & 0x3F] : '=');
        out.push_back((i + 2 < len) ? kB64Table[v & 0x3F] : '=');
    }
    return out;
}

std::string Base64UrlEncodeNoPad(const uint8_t* data, size_t len) {
    std::string s = Base64Encode(data, len);
    for (char& c : s) {
        if (c == '+') c = '-';
        else if (c == '/') c = '_';
    }
    while (!s.empty() && s.back() == '=') s.pop_back();
    return s;
}

std::vector<uint8_t> Base64Decode(const std::string& in) {
    std::vector<int> T(256, -1);
    for (int i = 0; i < 64; ++i) T[static_cast<unsigned char>(kB64Table[i])] = i;
    T[static_cast<unsigned char>('-')] = 62;
    T[static_cast<unsigned char>('_')] = 63;

    std::vector<uint8_t> out;
    int val = 0, valb = -8;
    for (unsigned char c : in) {
        if (T[c] == -1) continue;
        val = (val << 6) + T[c];
        valb += 6;
        if (valb >= 0) {
            out.push_back(static_cast<uint8_t>((val >> valb) & 0xFF));
            valb -= 8;
        }
    }
    return out;
}

// ASN.1 DER helpers for X.509 SubjectPublicKeyInfo (RSA)
void DerPushLength(std::vector<uint8_t>& out, size_t len) {
    if (len < 0x80) {
        out.push_back(static_cast<uint8_t>(len));
    } else if (len <= 0xFF) {
        out.push_back(0x81);
        out.push_back(static_cast<uint8_t>(len));
    } else {
        out.push_back(0x82);
        out.push_back(static_cast<uint8_t>((len >> 8) & 0xFF));
        out.push_back(static_cast<uint8_t>(len & 0xFF));
    }
}

std::vector<uint8_t> DerWrap(uint8_t tag, const std::vector<uint8_t>& inner) {
    std::vector<uint8_t> out;
    out.push_back(tag);
    DerPushLength(out, inner.size());
    out.insert(out.end(), inner.begin(), inner.end());
    return out;
}

std::vector<uint8_t> DerInteger(const uint8_t* bytes, size_t len) {
    while (len > 1 && bytes[0] == 0) {
        ++bytes;
        --len;
    }
    std::vector<uint8_t> inner;
    if (len > 0 && (bytes[0] & 0x80) != 0) inner.push_back(0x00);
    inner.insert(inner.end(), bytes, bytes + len);
    return DerWrap(0x02, inner);
}

struct RsaKeyPair {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_KEY_HANDLE hKey = nullptr;
    std::string spki_base64;

    ~RsaKeyPair() {
        if (hKey) BCryptDestroyKey(hKey);
        if (hAlg) BCryptCloseAlgorithmProvider(hAlg, 0);
    }

    bool Generate() {
        if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_RSA_ALGORITHM, nullptr, 0) != 0) return false;
        if (BCryptGenerateKeyPair(hAlg, &hKey, 2048, 0) != 0) return false;
        if (BCryptFinalizeKeyPair(hKey, 0) != 0) return false;

        ULONG cb = 0;
        if (BCryptExportKey(hKey, nullptr, BCRYPT_RSAPUBLIC_BLOB, nullptr, 0, &cb, 0) != 0) return false;
        std::vector<uint8_t> blob(cb);
        if (BCryptExportKey(hKey, nullptr, BCRYPT_RSAPUBLIC_BLOB, blob.data(), cb, &cb, 0) != 0) return false;

        auto* hdr = reinterpret_cast<const BCRYPT_RSAKEY_BLOB*>(blob.data());
        const uint8_t* exp = blob.data() + sizeof(BCRYPT_RSAKEY_BLOB);
        const uint8_t* mod = exp + hdr->cbPublicExp;

        std::vector<uint8_t> rsa_pub_seq_inner;
        auto der_mod = DerInteger(mod, hdr->cbModulus);
        auto der_exp = DerInteger(exp, hdr->cbPublicExp);
        rsa_pub_seq_inner.insert(rsa_pub_seq_inner.end(), der_mod.begin(), der_mod.end());
        rsa_pub_seq_inner.insert(rsa_pub_seq_inner.end(), der_exp.begin(), der_exp.end());
        auto rsa_pub_seq = DerWrap(0x30, rsa_pub_seq_inner);

        std::vector<uint8_t> bit_string_inner;
        bit_string_inner.push_back(0x00); // unused bits
        bit_string_inner.insert(bit_string_inner.end(), rsa_pub_seq.begin(), rsa_pub_seq.end());
        auto bit_string = DerWrap(0x03, bit_string_inner);

        // OID 1.2.840.113549.1.1.1 (rsaEncryption) + NULL
        const uint8_t alg_id[] = {0x30, 0x0D, 0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x01, 0x05, 0x00};
        std::vector<uint8_t> spki_inner(alg_id, alg_id + sizeof(alg_id));
        spki_inner.insert(spki_inner.end(), bit_string.begin(), bit_string.end());
        auto spki = DerWrap(0x30, spki_inner);

        spki_base64 = Base64Encode(spki.data(), spki.size());
        return true;
    }

    bool DecryptOaepSha256(const std::vector<uint8_t>& cipher, std::vector<uint8_t>& plain) const {
        if (!hKey || cipher.empty()) return false;
        BCRYPT_OAEP_PADDING_INFO pad{};
        pad.pszAlgId = BCRYPT_SHA256_ALGORITHM;
        ULONG cbOut = 0;
        NTSTATUS st = BCryptDecrypt(hKey, const_cast<PUCHAR>(cipher.data()), static_cast<ULONG>(cipher.size()),
                                    &pad, nullptr, 0, nullptr, 0, &cbOut, BCRYPT_PAD_OAEP);
        if (st != 0) return false;
        plain.resize(cbOut);
        st = BCryptDecrypt(hKey, const_cast<PUCHAR>(cipher.data()), static_cast<ULONG>(cipher.size()),
                           &pad, nullptr, 0, plain.data(), cbOut, &cbOut, BCRYPT_PAD_OAEP);
        if (st != 0) return false;
        plain.resize(cbOut);
        return true;
    }
};

bool Sha256(const uint8_t* data, size_t len, uint8_t out[32]) {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return false;
    bool ok = false;
    if (BCryptCreateHash(hAlg, &hHash, nullptr, 0, nullptr, 0, 0) == 0) {
        if (BCryptHashData(hHash, const_cast<PUCHAR>(data), static_cast<ULONG>(len), 0) == 0 &&
            BCryptFinishHash(hHash, out, 32, 0) == 0) {
            ok = true;
        }
        BCryptDestroyHash(hHash);
    }
    BCryptCloseAlgorithmProvider(hAlg, 0);
    return ok;
}

static constexpr const wchar_t* kDiscordUa =
    L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) "
    L"discord/1.0.9275 Chrome/134.0.6998.205 Electron/35.3.0 Safari/537.36";

std::string ExchangeRemoteAuthTicket(const std::string& ticket) {
    Json payload = Json::Object{{"ticket", ticket}};
    std::string body = payload.Dump();
    HINTERNET hSession = WinHttpOpen(kDiscordUa, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return "";
    HINTERNET hConnect = WinHttpConnect(hSession, L"discord.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    std::string result;
    if (hConnect) {
        HINTERNET hReq = WinHttpOpenRequest(hConnect, L"POST", L"/api/v9/users/@me/remote-auth/login",
                                            nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        if (hReq) {
            LPCWSTR hdrs = L"Content-Type: application/json\r\nOrigin: https://discord.com\r\nReferer: https://discord.com/login\r\n";
            if (WinHttpSendRequest(hReq, hdrs, -1L, const_cast<char*>(body.data()),
                                   static_cast<DWORD>(body.size()), static_cast<DWORD>(body.size()), 0) &&
                WinHttpReceiveResponse(hReq, nullptr)) {
                DWORD avail = 0;
                while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                    std::string chunk(avail, '\0');
                    DWORD read = 0;
                    if (WinHttpReadData(hReq, chunk.data(), avail, &read) && read > 0) {
                        result.append(chunk.data(), read);
                    } else break;
                }
            }
            WinHttpCloseHandle(hReq);
        }
        WinHttpCloseHandle(hConnect);
    }
    WinHttpCloseHandle(hSession);
    if (result.empty()) return "";
    Json parsed;
    if (!Json::Parse(result, parsed)) return "";
    return parsed["encrypted_token"].AsString();
}

} // namespace

RemoteAuthClient::RemoteAuthClient(AppState& state, NotifyCallback on_ui_dirty, TokenCallback on_token_received)
    : state_(state), on_ui_dirty_(std::move(on_ui_dirty)), on_token_received_(std::move(on_token_received)) {}

RemoteAuthClient::~RemoteAuthClient() {
    Stop();
}

void RemoteAuthClient::Start() {
    Stop();
    {
        std::lock_guard<std::mutex> lock(state_.mutex);
        state_.qr_matrix.clear();
        state_.qr_size = 0;
        state_.qr_url.clear();
        state_.qr_status = "Connecting to QR gateway...";
    }
    if (on_ui_dirty_) on_ui_dirty_();
    running_ = true;
    worker_thread_ = std::thread(&RemoteAuthClient::RunLoop, this);
}

void RemoteAuthClient::Stop() {
    running_ = false;
    if (ws_handle_) {
        HINTERNET h = static_cast<HINTERNET>(ws_handle_);
        ws_handle_ = nullptr;
        WinHttpWebSocketClose(h, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
        WinHttpCloseHandle(h);
    }
    if (worker_thread_.joinable()) {
        if (worker_thread_.get_id() == std::this_thread::get_id()) {
            worker_thread_.detach();
        } else {
            worker_thread_.join();
        }
    }
}

bool RemoteAuthClient::SendJson(const std::string& json_text) {
    if (!ws_handle_) return false;
    DWORD err = WinHttpWebSocketSend(static_cast<HINTERNET>(ws_handle_),
                                     WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
                                     const_cast<char*>(json_text.data()),
                                     static_cast<DWORD>(json_text.size()));
    return err == NO_ERROR;
}

void RemoteAuthClient::RunLoop() {
    RsaKeyPair rsa;
    if (!rsa.Generate()) {
        std::lock_guard<std::mutex> lock(state_.mutex);
        state_.qr_status = "RSA keygen failed.";
        if (on_ui_dirty_) on_ui_dirty_();
        return;
    }

    while (running_) {
        HINTERNET hSession = WinHttpOpen(kDiscordUa, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                         WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!hSession) break;

        HINTERNET hConnect = WinHttpConnect(hSession, L"remote-auth-gateway.discord.gg", INTERNET_DEFAULT_HTTPS_PORT, 0);
        HINTERNET hRequest = nullptr;
        HINTERNET hWs = nullptr;
        DWORD last_err = 0;

        if (hConnect) {
            hRequest = WinHttpOpenRequest(hConnect, L"GET", L"/?v=2", nullptr, WINHTTP_NO_REFERER,
                                          WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
            if (hRequest) {
                WinHttpSetOption(hRequest, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0);
                LPCWSTR origin = L"Origin: https://discord.com\r\n";
                if (WinHttpSendRequest(hRequest, origin, -1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                    WinHttpReceiveResponse(hRequest, nullptr)) {
                    hWs = WinHttpWebSocketCompleteUpgrade(hRequest, 0);
                }
                if (!hWs) last_err = GetLastError();
                WinHttpCloseHandle(hRequest);
            }
        }

        if (!hWs) {
            {
                std::lock_guard<std::mutex> lock(state_.mutex);
                state_.qr_status = "QR gateway retry (err " + std::to_string(last_err) + ")...";
            }
            if (on_ui_dirty_) on_ui_dirty_();
            if (hConnect) WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            for (int i = 0; i < 30 && running_; ++i) Sleep(100);
            continue;
        }

        ws_handle_ = hWs;
        std::atomic<int> hb_ms{41250};
        std::atomic<bool> hb_active{false};
        std::thread hb_thread([&]() {
            while (running_ && ws_handle_) {
                for (int elapsed = 0; elapsed < hb_ms.load() && running_ && ws_handle_; elapsed += 200) {
                    Sleep(200);
                }
                if (running_ && ws_handle_ && hb_active.load()) {
                    SendJson("{\"op\":\"heartbeat\"}");
                }
            }
        });

        std::string msg_buf;
        while (running_ && ws_handle_) {
            std::vector<char> chunk(8192);
            DWORD bytes_read = 0;
            WINHTTP_WEB_SOCKET_BUFFER_TYPE buf_type{};
            DWORD err = WinHttpWebSocketReceive(hWs, chunk.data(), static_cast<DWORD>(chunk.size()), &bytes_read, &buf_type);
            if (err != NO_ERROR || buf_type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) break;

            msg_buf.append(chunk.data(), bytes_read);
            if (buf_type == WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE) continue;

            Json doc;
            bool ok_json = Json::Parse(msg_buf, doc);
            msg_buf.clear();
            if (!ok_json) continue;
            std::string op = doc["op"].AsString();

            if (op == "hello") {
                int interval = static_cast<int>(doc["heartbeat_interval"].AsInt(41250));
                if (interval > 1000) hb_ms = interval;
                hb_active = true;
                Json init_msg = Json::Object{{"op", "init"}, {"encoded_public_key", rsa.spki_base64}};
                SendJson(init_msg.Dump());
            } else if (op == "nonce_proof") {
                auto enc = Base64Decode(doc["encrypted_nonce"].AsString());
                std::vector<uint8_t> plain;
                uint8_t digest[32]{};
                if (rsa.DecryptOaepSha256(enc, plain) && Sha256(plain.data(), plain.size(), digest)) {
                    std::string proof = Base64UrlEncodeNoPad(digest, 32);
                    SendJson("{\"op\":\"nonce_proof\",\"proof\":\"" + proof + "\"}");
                }
            } else if (op == "pending_remote_init") {
                std::string fp = doc["fingerprint"].AsString();
                if (!fp.empty()) {
                    std::string url = "https://discord.com/ra/" + fp;
                    QrMatrix qr = EncodeQrCode(url);
                    {
                        std::lock_guard<std::mutex> lock(state_.mutex);
                        state_.qr_url = url;
                        state_.qr_size = qr.size;
                        state_.qr_matrix = std::move(qr.modules);
                        state_.qr_status = "Scan with Discord mobile app";
                    }
                    if (on_ui_dirty_) on_ui_dirty_();
                }
            } else if (op == "pending_ticket") {
                auto enc = Base64Decode(doc["encrypted_user_payload"].AsString());
                std::vector<uint8_t> plain;
                if (rsa.DecryptOaepSha256(enc, plain)) {
                    std::string payload(plain.begin(), plain.end());
                    size_t last_colon = payload.rfind(':');
                    std::string username = (last_colon != std::string::npos) ? payload.substr(last_colon + 1) : "mobile user";
                    {
                        std::lock_guard<std::mutex> lock(state_.mutex);
                        state_.qr_status = "Scanned by " + username + " - confirm on phone!";
                    }
                    if (on_ui_dirty_) on_ui_dirty_();
                }
            } else if (op == "pending_login") {
                std::string ticket = doc["ticket"].AsString();
                if (!ticket.empty()) {
                    {
                        std::lock_guard<std::mutex> lock(state_.mutex);
                        state_.qr_status = "Logging you in...";
                    }
                    if (on_ui_dirty_) on_ui_dirty_();
                    std::string enc_tok = ExchangeRemoteAuthTicket(ticket);
                    std::vector<uint8_t> plain_tok;
                    if (!enc_tok.empty() && rsa.DecryptOaepSha256(Base64Decode(enc_tok), plain_tok)) {
                        std::string token(plain_tok.begin(), plain_tok.end());
                        running_ = false;
                        if (on_token_received_) on_token_received_(token);
                        break;
                    } else {
                        std::lock_guard<std::mutex> lock(state_.mutex);
                        state_.qr_status = "Ticket exchange failed. Reconnecting...";
                        if (on_ui_dirty_) on_ui_dirty_();
                        break;
                    }
                }
            } else if (op == "cancel") {
                {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    state_.qr_matrix.clear();
                    state_.qr_size = 0;
                    state_.qr_status = "QR login cancelled. Reconnecting...";
                }
                if (on_ui_dirty_) on_ui_dirty_();
                break;
            }
        }

        ws_handle_ = nullptr;
        if (hb_thread.joinable()) hb_thread.join();
        WinHttpCloseHandle(hWs);
        if (hConnect) WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);

        if (running_) {
            {
                std::lock_guard<std::mutex> lock(state_.mutex);
                state_.qr_matrix.clear();
                state_.qr_size = 0;
                state_.qr_status = "Refreshing QR code...";
            }
            if (on_ui_dirty_) on_ui_dirty_();
            Sleep(1500);
        }
    }
}

} // namespace discord
