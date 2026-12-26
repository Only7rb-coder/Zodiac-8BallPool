#ifndef KEYLOGIN_H
#define KEYLOGIN_H

#include <iostream>
#include <string>
#include <fstream>
#include <sstream>
#include <random>
#include <chrono>
#include <ctime>
#include <vector>
#include <algorithm>
#include <curl/curl.h>
#include <map>
#include <mutex>
#include <atomic>
#include <thread>
#include <cstring>
#include <sys/stat.h>
#include <pthread.h>


#include "ca_bundle.h"

// Defined in main.cpp; the menu reads this atomic value for the live timer.
extern std::atomic<long long> g_ExpiryTime;

// ============================================
// Server Configuration
// ============================================

const std::string API_BASE_URL = "https://watanengine.x10.mx/connect";
const std::string API_AUTO_REGISTER_URL = "https://watanengine.x10.mx/api/license/auto-register";
const std::string API_VALIDATE_URL = "https://eyad.vipx.space/validate";
const std::string API_LOG_URL = "https://eyad.vipx.space/log_security";
const std::string DEFAULT_GAME = "pubg";

// ✅ نمط بيانات الدخول
const std::string USERNAME_PREFIX = "VANTHOR";
const int USERNAME_DIGITS = 7;       // 7 + 7 = 14 حرف
const std::string PASSWORD_PREFIX = "vanthor";
const int PASSWORD_RANDOM = 13;      // 7 + 13 = 20 حرف

// ============================================
// Global Variables
// ============================================

extern bool bValid;
extern bool is_logging_in;
extern std::string g_Token;
extern std::string g_Auth;
extern std::string g_ExpTime;
extern std::string ERROR_MESSAGE;
extern int64_t g_server_time_offset;
extern std::string g_server_exp_raw;
extern int64_t g_expiry_timestamp;
extern std::atomic<bool> g_key_revoked;
extern std::string g_server_time_str;
extern std::string g_LoginUsername;
extern std::string g_LoginPassword;

// Default values
bool bValid = false;
bool is_logging_in = false;
std::string g_Token = "";
std::string g_Auth = "";
std::string g_ExpTime = "N/A";
std::string ERROR_MESSAGE = "";
int64_t g_server_time_offset = 0;
std::string g_server_exp_raw = "";
int64_t g_expiry_timestamp = 0;
std::atomic<bool> g_key_revoked(false);
std::string g_server_time_str = "";
std::string g_LoginUsername = "";
std::string g_LoginPassword = "";
// 0=idle, 1=request in progress, 2=credentials ready, 3=failed.
static std::atomic<int> g_autoRegisterState(0);
static std::mutex g_autoRegisterMutex;
static std::string g_autoRegisterUsername;
static std::string g_autoRegisterPassword;
static std::mutex g_login_mutex;
static std::atomic<bool> g_is_revalidating(false);

// ============================================
// ✅ Helper: تنظيف النص
// ============================================

static inline void trimInPlace(std::string& s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\n' || s.front() == '\r' || s.front() == '\t')) s.erase(s.begin());
    while (!s.empty() && (s.back() == ' ' || s.back() == '\n' || s.back() == '\r' || s.back() == '\t')) s.pop_back();
}

// ============================================
// ✅ Helper: فصل USER:PASS
// ============================================

/**
 * يفصل نص بصيغة USER:PASS (أو USER|PASS أو USER\nPASS) إلى مكونين
 * المدخل: "VANTHOR5375263:vanthorkfi8484kfjtbr"
 * الإخراج: outUser = "VANTHOR5375263", outPass = "vanthorkfi8484kfjtbr"
 */
static bool parseCredentials(const std::string& input, std::string& outUser, std::string& outPass) {
    std::string s = input;
    trimInPlace(s);
    outUser.clear();
    outPass.clear();

    if (s.empty()) return false;

    // ":" أولاً
    size_t pos = s.find(':');
    if (pos != std::string::npos) {
        outUser = s.substr(0, pos);
        outPass = s.substr(pos + 1);
        trimInPlace(outUser);
        trimInPlace(outPass);
        return !outUser.empty() && !outPass.empty();
    }

    // "|" ثانياً
    pos = s.find('|');
    if (pos != std::string::npos) {
        outUser = s.substr(0, pos);
        outPass = s.substr(pos + 1);
        trimInPlace(outUser);
        trimInPlace(outPass);
        return !outUser.empty() && !outPass.empty();
    }

    // "\n" ثالثاً
    pos = s.find('\n');
    if (pos == std::string::npos) pos = s.find('\r');
    if (pos != std::string::npos) {
        outUser = s.substr(0, pos);
        outPass = s.substr(pos + 1);
        trimInPlace(outUser);
        trimInPlace(outPass);
        return !outUser.empty() && !outPass.empty();
    }

    return false;
}

/**
 * ✅ التحقق من صيغة USERNAME (VANTHOR + 7 أرقام)
 */
static bool isValidUsernameFormat(const std::string& username) {
    if (username.length() != 14) return false;
    if (username.substr(0, USERNAME_PREFIX.length()) != USERNAME_PREFIX) return false;

    for (size_t i = USERNAME_PREFIX.length(); i < username.length(); i++) {
        if (username[i] < '0' || username[i] > '9') return false;
    }
    return true;
}

// ============================================
// HTTP Functions
// ============================================

size_t WriteCallback(void* contents, size_t size, size_t nmemb, std::string* response) {
    size_t totalSize = size * nmemb;
    response->append((char*)contents, totalSize);
    return totalSize;
}

std::string urlEncode(const std::string& value) {
    CURL* curl = curl_easy_init();
    if (!curl) return value;
    char* encoded = curl_easy_escape(curl, value.c_str(), (int)value.length());
    std::string result(encoded ? encoded : value);
    if (encoded) curl_free(encoded);
    curl_easy_cleanup(curl);
    return result;
}

static bool create_directory_recursive(const char* path) {
    std::string p(path);
    if (p.empty()) return false;
    if (p[p.size() - 1] == '/') p.resize(p.size() - 1);
    size_t pos = 0;
    if (p[0] == '/') pos = 1;
    while ((pos = p.find('/', pos)) != std::string::npos) {
        std::string sub = p.substr(0, pos);
        ::mkdir(sub.c_str(), 0755);
        pos++;
    }
    ::mkdir(p.c_str(), 0755);
    return true;
}

static std::string QpPrepareCaBundle() {
    static std::string bundlePath;
    static std::once_flag bundleOnce;
    std::call_once(bundleOnce, []() {
        if (PACKAGE_NAME.empty()) return;
        const std::string directory = "/data/user_de/0/" + PACKAGE_NAME + "/no_backup";
        create_directory_recursive(directory.c_str());
        bundlePath = directory + "/watanengine-ca-bundle.pem";
        const std::streamoff expectedSize = static_cast<std::streamoff>(sizeof(QP_CA_BUNDLE_PEM) - 1);

        {
            std::ifstream existing(bundlePath, std::ios::binary | std::ios::ate);
            if (existing && static_cast<std::streamoff>(existing.tellg()) == expectedSize) {
                existing.seekg(0, std::ios::beg);
                char prefix[3] = {0};
                existing.read(prefix, sizeof(prefix));
                if (existing.gcount() == static_cast<std::streamsize>(sizeof(prefix)) && prefix[0] == '#' && prefix[1] == '#') {
                    chmod(bundlePath.c_str(), S_IRUSR | S_IWUSR);
                    return;
                }
            }
        }

        std::ofstream output(bundlePath, std::ios::binary | std::ios::trunc);
        if (!output) { bundlePath.clear(); return; }
        output.write(QP_CA_BUNDLE_PEM, expectedSize);
        output.close();
        if (!output) { bundlePath.clear(); return; }
        chmod(bundlePath.c_str(), S_IRUSR | S_IWUSR);
    });
    return bundlePath;
}

std::string httpPost(const std::string& url, const std::string& postData, long timeout = 15L) {
    CURL* curl = curl_easy_init();
    std::string response;
    char errorBuffer[CURL_ERROR_SIZE] = {0};

    if (!curl) {
        ERROR_MESSAGE = "Failed to initialize HTTP client";
        return "";
    }

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, postData.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, timeout);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errorBuffer);

    // SSL verification
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    const std::string caBundlePath = QpPrepareCaBundle();
    if (!caBundlePath.empty()) curl_easy_setopt(curl, CURLOPT_CAINFO, caBundlePath.c_str());

    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    struct curl_slist* headers = NULL;
    headers = curl_slist_append(headers, "Content-Type: application/x-www-form-urlencoded");
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);

    CURLcode res = curl_easy_perform(curl);
    long responseCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &responseCode);

    if (res != CURLE_OK) {
        const std::string detail = errorBuffer[0] ? errorBuffer : curl_easy_strerror(res);
        ERROR_MESSAGE = "Connection failed: " + detail;
    } else if (response.empty()) {
        ERROR_MESSAGE = "Server returned an empty response (HTTP " + std::to_string(responseCode) + ")";
    }

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    return response;
}

// ============================================
// JSON Parser
// ============================================

std::string extractJsonString(const std::string& json, const std::string& key) {
    std::string searchKey = "\"" + key + "\"";
    size_t keyPos = json.find(searchKey);
    if (keyPos == std::string::npos) return "";

    size_t colonPos = json.find(':', keyPos + searchKey.length());
    if (colonPos == std::string::npos) return "";

    size_t valueStart = colonPos + 1;
    while (valueStart < json.length() && (json[valueStart] == ' ' || json[valueStart] == '\t' || json[valueStart] == '\n' || json[valueStart] == '\r')) {
        valueStart++;
    }

    if (valueStart >= json.length()) return "";

    if (json[valueStart] == '"') {
        size_t quote1 = valueStart;
        size_t quote2 = json.find('"', quote1 + 1);
        if (quote2 == std::string::npos) return "";
        return json.substr(quote1 + 1, quote2 - quote1 - 1);
    }

    size_t valueEnd = json.find_first_of(",}\n\r", valueStart);
    if (valueEnd == std::string::npos) valueEnd = json.length();
    std::string rawVal = json.substr(valueStart, valueEnd - valueStart);
    while (!rawVal.empty() && (rawVal.back() == ' ' || rawVal.back() == '\t')) rawVal.pop_back();
    return rawVal;
}

bool extractJsonBool(const std::string& json, const std::string& key) {
    std::string searchKey = "\"" + key + "\"";
    size_t keyPos = json.find(searchKey);
    if (keyPos == std::string::npos) return false;

    size_t colonPos = json.find(':', keyPos + searchKey.length());
    if (colonPos == std::string::npos) return false;

    size_t valueStart = colonPos + 1;
    while (valueStart < json.length() && (json[valueStart] == ' ' || json[valueStart] == '\t')) {
        valueStart++;
    }

    if (valueStart >= json.length()) return false;

    size_t valueEnd = json.length();
    int braceLevel = 0;
    for (size_t i = valueStart; i < json.length(); i++) {
        char c = json[i];
        if (c == '{' || c == '[') braceLevel++;
        else if (c == '}' || c == ']') {
            if (braceLevel == 0) { valueEnd = i; break; }
            braceLevel--;
        }
        else if (c == ',' && braceLevel == 0) {
            valueEnd = i;
            break;
        }
    }

    std::string value = json.substr(valueStart, valueEnd - valueStart);
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t' || value.front() == '\n' || value.front() == '\r'))
        value = value.substr(1);
    while (!value.empty() && (value.back() == ' ' || value.back() == '\t' || value.back() == '\n' || value.back() == '\r'))
        value.pop_back();

    if (value == "true") return true;
    if (value.length() >= 4 && value.substr(0, 4) == "true" &&
        (value.length() == 4 || value[4] == ',' || value[4] == ' ' || value[4] == '\n' || value[4] == '\r' || value[4] == '}'))
        return true;

    return false;
}

int64_t extractJsonInt64(const std::string& json, const std::string& key) {
    std::string raw = extractJsonString(json, key);
    if (raw.empty()) return 0;
    if (!raw.empty() && raw.front() == '"' && raw.back() == '"') {
        raw = raw.substr(1, raw.length() - 2);
    }
    char* end = nullptr;
    long long result = std::strtoll(raw.c_str(), &end, 10);
    if (end == raw.c_str() || *end != '\0')
        return 0;
    return (int64_t)result;
}

// ============================================
// Server Time Synchronization
// ============================================

int64_t getAdjustedTime() {
    return (int64_t)time(nullptr) + g_server_time_offset;
}

int64_t parseDateTimeToTimestamp(const std::string& dateStr) {
    if (dateStr.empty() || dateStr == "N/A") return 0;

    try {
        size_t endPos;
        int64_t ts = std::stoll(dateStr, &endPos);
        if (endPos == dateStr.length()) return ts;
    } catch (...) {}

    int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
    if (sscanf(dateStr.c_str(), "%d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &s) >= 3) {
        struct tm tmg = {};
        tmg.tm_year = y - 1900;
        tmg.tm_mon  = mo - 1;
        tmg.tm_mday = d;
        tmg.tm_hour = h;
        tmg.tm_min  = mi;
        tmg.tm_sec  = s;
        tmg.tm_isdst = -1;
        return (int64_t)mktime(&tmg);
    }

    if (sscanf(dateStr.c_str(), "%d/%d/%d %d:%d:%d", &y, &mo, &d, &h, &mi, &s) >= 3) {
        struct tm tmg = {};
        tmg.tm_year = y - 1900;
        tmg.tm_mon  = mo - 1;
        tmg.tm_mday = d;
        tmg.tm_hour = h;
        tmg.tm_min  = mi;
        tmg.tm_sec  = s;
        tmg.tm_isdst = -1;
        return (int64_t)mktime(&tmg);
    }

    if (sscanf(dateStr.c_str(), "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &s) >= 3) {
        struct tm tmg = {};
        tmg.tm_year = y - 1900;
        tmg.tm_mon  = mo - 1;
        tmg.tm_mday = d;
        tmg.tm_hour = h;
        tmg.tm_min  = mi;
        tmg.tm_sec  = s;
        tmg.tm_isdst = -1;
        return (int64_t)mktime(&tmg);
    }

    return 0;
}

// ============================================
// HWID
// ============================================

std::string getHWID() {
    std::ifstream hwid_file(".hwid");
    if (hwid_file.is_open()) {
        std::string id;
        std::getline(hwid_file, id);
        hwid_file.close();
        if (!id.empty()) return id;
    }

    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, 15);
    const char* chars = "0123456789ABCDEF";
    std::string hwid;
    for (int i = 0; i < 32; i++) {
        hwid += chars[dis(gen)];
    }

    std::ofstream out_file(".hwid");
    if (out_file.is_open()) {
        out_file << hwid;
        out_file.close();
    }

    return hwid;
}

// ============================================
// Server Verification
// ============================================

/**
 * ✅ التحقق من بيانات الدخول مع السيرفر
 * يُرسل: game + username + password + serial
 * يُرجع true فقط لو response فيه "status":true
 */
bool verifyWithYourServer(const std::string& username, const std::string& password, const std::string& hwid) {
    std::string postData = "game=" + urlEncode(DEFAULT_GAME) +
                           "&username=" + urlEncode(username) +
                           "&password=" + urlEncode(password) +
                           "&serial=" + urlEncode(hwid);

    ERROR_MESSAGE = "";

    int64_t local_before = (int64_t)time(nullptr);

    std::string response = httpPost(API_BASE_URL, postData);

    int64_t local_after = (int64_t)time(nullptr);

    if (response.empty()) {
        if (ERROR_MESSAGE.empty()) ERROR_MESSAGE = "Server returned an empty response";
        return false;
    }

    while (!response.empty() && (response.front() == ' ' || response.front() == '\n' || response.front() == '\r'))
        response = response.substr(1);
    while (!response.empty() && (response.back() == ' ' || response.back() == '\n' || response.back() == '\r'))
        response.pop_back();

    if (response.empty() || response[0] != '{') {
        ERROR_MESSAGE = "Invalid server response";
        return false;
    }

    bool statusOk = false;
    if (response.find("\"status\":true") != std::string::npos) statusOk = true;
    else if (response.find("\"status\": true") != std::string::npos) statusOk = true;

    if (!statusOk) {
        std::string reason = extractJsonString(response, "reason");
        if (reason.empty()) reason = extractJsonString(response, "message");
        if (reason.empty()) reason = extractJsonString(response, "error");
        if (!reason.empty()) {
            ERROR_MESSAGE = reason;
        } else {
            ERROR_MESSAGE = "Invalid username or password";
        }
        return false;
    }

    // === SUCCESS ===

    // EXP
    std::string expiry = extractJsonString(response, "EXP");
    if (expiry.empty()) expiry = extractJsonString(response, "exp");
    if (expiry.empty()) expiry = extractJsonString(response, "expiry");
    if (expiry.empty()) expiry = extractJsonString(response, "expires_at");
    if (expiry.empty()) expiry = extractJsonString(response, "exdate");

    if (!expiry.empty() && expiry != "N/A") {
        g_ExpTime = expiry;
        g_server_exp_raw = expiry;
        g_expiry_timestamp = parseDateTimeToTimestamp(expiry);
        g_ExpiryTime.store(static_cast<long long>(g_expiry_timestamp));
    } else {
        g_ExpTime = "N/A";
        g_server_exp_raw = "";
        g_expiry_timestamp = 0;
        g_ExpiryTime.store(0);
    }

    // Server time
    std::string serverTimeStr = extractJsonString(response, "server_time");
    if (serverTimeStr.empty()) serverTimeStr = extractJsonString(response, "time");
    if (serverTimeStr.empty()) serverTimeStr = extractJsonString(response, "now");

    if (!serverTimeStr.empty()) {
        g_server_time_str = serverTimeStr;
        int64_t server_ts = parseDateTimeToTimestamp(serverTimeStr);
        if (server_ts > 0) {
            int64_t local_mid = local_before + (local_after - local_before) / 2;
            g_server_time_offset = server_ts - local_mid;
        }
    } else {
        g_server_time_offset = 0;
        g_server_time_str = "";
    }

    // Token
    std::string token = extractJsonString(response, "token");
    if (!token.empty()) {
        g_Token = token;
        g_Auth = token;
    } else {
        g_Token = password;
        g_Auth = password;
    }

    // Expiry check
    if (g_expiry_timestamp > 0) {
        int64_t adjustedNow = getAdjustedTime();
        if (adjustedNow >= g_expiry_timestamp) {
            ERROR_MESSAGE = "License has expired";
            return false;
        }
    }

    return true;
}

// ============================================
// One-tap account registration
// ============================================

bool requestAutoRegistration(const std::string& androidID,
                             std::string& outUsername,
                             std::string& outPassword) {
    outUsername.clear();
    outPassword.clear();
    if (androidID.empty() || androidID.size() > 256) {
        ERROR_MESSAGE = "Cannot identify this device";
        return false;
    }

    const std::string postData = "app_id=" + urlEncode("watan_main") +
                                 "&game=" + urlEncode(DEFAULT_GAME) +
                                 "&serial=" + urlEncode(androidID);
    std::string response = httpPost(API_AUTO_REGISTER_URL, postData, 20L);
    if (response.empty()) {
        if (ERROR_MESSAGE.empty()) ERROR_MESSAGE = "Registration server returned an empty response";
        return false;
    }

    while (!response.empty() && (response.front() == ' ' || response.front() == '\n' || response.front() == '\r' || response.front() == '\t'))
        response.erase(response.begin());
    while (!response.empty() && (response.back() == ' ' || response.back() == '\n' || response.back() == '\r' || response.back() == '\t'))
        response.pop_back();
    if (response.empty() || response.front() != '{') {
        ERROR_MESSAGE = "Invalid registration server response";
        return false;
    }

    if (!extractJsonBool(response, "status")) {
        std::string reason = extractJsonString(response, "message");
        if (reason.empty()) reason = extractJsonString(response, "reason");
        ERROR_MESSAGE = reason.empty() ? "Automatic registration is unavailable" : reason;
        return false;
    }

    outUsername = extractJsonString(response, "username");
    outPassword = extractJsonString(response, "password");
    if (!isValidUsernameFormat(outUsername) || outPassword.size() != 20) {
        outUsername.clear();
        outPassword.clear();
        ERROR_MESSAGE = "The server returned invalid account credentials";
        return false;
    }

    ERROR_MESSAGE.clear();
    return true;
}

// ============================================
// Periodic Re-validation
// ============================================

void revalidateKeyPeriodic(const std::string& username,
                            const std::string& password,
                            const std::string& hwid) {
    if (g_is_revalidating.load()) return;
    g_is_revalidating.store(true);

    std::string postData = "game=" + urlEncode(DEFAULT_GAME) +
                           "&username=" + urlEncode(username) +
                           "&password=" + urlEncode(password) +
                           "&serial=" + urlEncode(hwid);

    std::string response = httpPost(API_BASE_URL, postData);

    g_is_revalidating.store(false);

    if (response.empty()) return;

    while (!response.empty() && (response.front() == ' ' || response.front() == '\n' || response.front() == '\r'))
        response = response.substr(1);
    while (!response.empty() && (response.back() == ' ' || response.back() == '\n' || response.back() == '\r'))
        response.pop_back();

    if (response.empty() || response[0] != '{') return;

    bool statusOk = false;
    if (response.find("\"status\":true") != std::string::npos) statusOk = true;
    else if (response.find("\"status\": true") != std::string::npos) statusOk = true;

    if (!statusOk) {
        g_key_revoked.store(true);
        logged_in = false;
        bValid = false;
        g_Token = "";
        g_Auth = "";
        g_ExpTime = "N/A";
        g_server_exp_raw = "";
        g_expiry_timestamp = 0;
        g_ExpiryTime.store(0);

        std::string reason = extractJsonString(response, "reason");
        if (reason.empty()) reason = extractJsonString(response, "message");
        ERROR_MESSAGE = reason.empty() ? "Account has been disabled" : reason;
        return;
    }

    // تحديث EXP
    std::string expiry = extractJsonString(response, "EXP");
    if (expiry.empty()) expiry = extractJsonString(response, "exdate");
    if (!expiry.empty() && expiry != "N/A") {
        g_ExpTime = expiry;
        g_server_exp_raw = expiry;
        g_expiry_timestamp = parseDateTimeToTimestamp(expiry);
        g_ExpiryTime.store(static_cast<long long>(g_expiry_timestamp));
    }

    // تحديث وقت السيرفر
    std::string serverTimeStr = extractJsonString(response, "server_time");
    if (!serverTimeStr.empty()) {
        g_server_time_str = serverTimeStr;
        int64_t server_ts = parseDateTimeToTimestamp(serverTimeStr);
        if (server_ts > 0) {
            g_server_time_offset = server_ts - (int64_t)time(nullptr);
        }
    }
}

struct RevalidateCtx {
    std::string username;
    std::string password;
    std::string hwid;
};

static void* revalidate_thread(void* arg) {
    auto ctx = static_cast<RevalidateCtx*>(arg);
    revalidateKeyPeriodic(ctx->username, ctx->password, ctx->hwid);
    delete ctx;
    return nullptr;
}

static std::chrono::steady_clock::time_point g_last_revalidate_time;
static bool g_revalidate_initialized = false;

void maybeRevalidateKey(const std::string& username,
                        const std::string& password,
                        const std::string& hwid) {
    if (!logged_in || username.empty() || password.empty()) return;

    if (!g_revalidate_initialized) {
        g_last_revalidate_time = std::chrono::steady_clock::now();
        g_revalidate_initialized = true;
        return;
    }

    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - g_last_revalidate_time).count();

    if (elapsed >= 60) {
        g_last_revalidate_time = now;
        auto* ctx = new RevalidateCtx{std::move(u), std::move(p), std::move(h)};
        pthread_t t;
        pthread_create(&t, nullptr, revalidate_thread, ctx);
        pthread_detach(t);
    }
}

// ============================================
// Check Expiry
// ============================================

bool isKeyExpired() {
    if (g_key_revoked.load()) return true;
    if (g_expiry_timestamp <= 0) return false;

    int64_t adjustedNow = getAdjustedTime();
    return adjustedNow >= g_expiry_timestamp;
}

// ============================================
// Main Login Function
// ============================================

/**
 * ✅ Login - يقبل:
 *   1. Login(id, "VANTHOR5375263", "vanthorkfi8484kfjtbr")       → حقلين
 *   2. Login(id, "VANTHOR5375263:vanthorkfi8484kfjtbr")          → حقل موحّد
 *   3. Login(id, "VANTHOR5375263:vanthorkfi8484kfjtbr", "")      → حقل موحّد + فراغ
 */
bool Login(std::string androidID, std::string username, std::string password) {
    std::lock_guard<std::mutex> lock(g_login_mutex);

    is_logging_in = true;
    ERROR_MESSAGE = "";

    if (androidID.empty()) {
        ERROR_MESSAGE = "Cannot get device ID";
        is_logging_in = false;
        return false;
    }

    trimInPlace(username);
    trimInPlace(password);

    // ✅ الحالة 1: password فاضي و username فيه USER:PASS
    if (password.empty() && !username.empty()) {
        std::string parsedUser, parsedPass;
        if (parseCredentials(username, parsedUser, parsedPass)) {
            username = parsedUser;
            password = parsedPass;
        }
    }

    // ✅ التحقق من المدخلات
    if (username.empty() || password.empty()) {
        ERROR_MESSAGE = "Username and password are required";
        is_logging_in = false;
        return false;
    }

    // ✅ التحقق من الصيغة (اختياري - يمكن تعطيله للسماح بأنماط أخرى)
    if (!isValidUsernameFormat(username)) {
        // ⚠️ لو تريد السماح بأي username، احذف هذه الكتلة
        // حالياً نسمح فقط بـ VANTHOR + 7 أرقام
        ERROR_MESSAGE = "Invalid username format";
        is_logging_in = false;
        return false;
    }

    // ✅ التحقق من السيرفر
    if (verifyWithYourServer(username, password, androidID)) {
        logged_in = true;
        g_LoginUsername = username;
        g_LoginPassword = password;
        bValid = true;
        g_key_revoked.store(false);
        is_logging_in = false;

        g_revalidate_initialized = false;
        g_last_revalidate_time = std::chrono::steady_clock::now();
        return true;
    }

    logged_in = false;
    g_Token = "";
    g_Auth = "";
    g_LoginPassword = "";
    bValid = false;
    g_key_revoked.store(false);
    is_logging_in = false;
    return false;
}

/**
 * ✅ Overload: يقبل credentials موحّد في مفتاح واحد
 * مثال: Login(id, "VANTHOR5375263:vanthorkfi8484kfjtbr")
 */
bool Login(std::string androidID, std::string credentials) {
    return Login(androidID, credentials, "");
}

/**
 * ✅ استرجاع الجلسة — يقبل:
 *   - (username, password) منفصلين
 *   - credentials موحّد
 */
bool LoginWithSavedCredentials(const std::string& username, const std::string& password) {
    if (username.empty()) return false;

    JNIEnv* env = nullptr;
    jint getEnvResult = VM->GetEnv((void**)&env, JNI_VERSION_1_6);
    if (getEnvResult == JNI_EDETACHED) {
        if (VM->AttachCurrentThread(&env, nullptr) != 0) return false;
    } else if (getEnvResult != JNI_OK) {
        return false;
    }

    std::string androidId = "";
    if (env) {
        androidId = getAndroidID(env);
    }

    if (androidId.empty()) return false;

    return Login(androidId, username, password);
}

/**
 * ✅ استرجاع الجلسة من نص موحّد
 * مثال: LoginWithSavedKey("VANTHOR5375263:vanthorkfi8484kfjtbr")
 */
bool LoginWithSavedKey(const std::string& saved_credentials) {
    if (saved_credentials.empty()) return false;

    JNIEnv* env = nullptr;
    jint getEnvResult = VM->GetEnv((void**)&env, JNI_VERSION_1_6);
    if (getEnvResult == JNI_EDETACHED) {
        if (VM->AttachCurrentThread(&env, nullptr) != 0) return false;
    } else if (getEnvResult != JNI_OK) {
        return false;
    }

    std::string androidId = "";
    if (env) {
        androidId = getAndroidID(env);
    }

    if (androidId.empty()) return false;

    return Login(androidId, saved_credentials);
}

#endif // KEYLOGIN_H
