#include "remote_panel.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <pthread.h>
#include <thread>
#include <utility>
#include "json/json.hpp"
#include "../include/java.h"

#ifndef QP_REMOTE_SETTINGS_URL
#define QP_REMOTE_SETTINGS_URL "https://watanengine.x10.mx/api/remote/settings"
#endif
#ifndef QP_LOCAL_APP_VERSION
#define QP_LOCAL_APP_VERSION "1.0"
#endif
#ifndef QP_REMOTE_APP_ID
#define QP_REMOTE_APP_ID "watan_main"
#endif

namespace {
using nlohmann::json;
constexpr std::size_t kMaxResponseBytes = 512 * 1024;
constexpr int kPollSeconds = 60;

std::mutex g_stateMutex;
QpRemotePanelSnapshot g_state;
std::mutex g_waitMutex;
std::condition_variable g_waitCondition;
std::atomic<bool> g_started(false);
std::atomic<bool> g_refreshRequested(true);

void SetConnectionError(const std::string& message) {
    std::lock_guard<std::mutex> lock(g_stateMutex);
    g_state.connectionError = message;
}

std::string Text(const json& object, const char* key) {
    if (!object.is_object()) return {};
    const auto it = object.find(key);
    if (it == object.end() || it->is_null()) return {};
    if (it->is_string()) return it->get<std::string>();
    if (it->is_number_integer() || it->is_number_unsigned() || it->is_number_float()) return it->dump();
    return {};
}

bool Flag(const json& object, const char* key, bool fallback) {
    if (!object.is_object()) return fallback;
    const auto it = object.find(key);
    if (it == object.end() || it->is_null()) return fallback;
    if (it->is_boolean()) return it->get<bool>();
    if (it->is_number()) return it->get<double>() != 0.0;
    if (it->is_string()) {
        const std::string value = it->get<std::string>();
        return value == "1" || value == "true" || value == "yes";
    }
    return fallback;
}

int Integer(const json& object, const char* key, int fallback) {
    if (!object.is_object()) return fallback;
    const auto it = object.find(key);
    if (it == object.end() || it->is_null()) return fallback;
    if (it->is_number()) return it->get<int>();
    if (it->is_string()) {
        const std::string value = it->get<std::string>();
        char* end = nullptr;
        long result = std::strtol(value.c_str(), &end, 10);
        if (end != value.c_str() && *end == '\0')
            return static_cast<int>(result);
    }
    return fallback;
}

int VersionPart(const std::string& version, std::size_t& cursor) {
    while (cursor < version.size() && (version[cursor] == 'v' || version[cursor] == 'V' || version[cursor] == '.')) ++cursor;
    int value = 0;
    while (cursor < version.size() && version[cursor] >= '0' && version[cursor] <= '9') {
        value = std::min(999999, value * 10 + (version[cursor] - '0'));
        ++cursor;
    }
    return value;
}

bool IsOlderVersion(const std::string& local, const std::string& required) {
    if (required.empty()) return false;
    std::size_t localCursor = 0;
    std::size_t requiredCursor = 0;
    for (int i = 0; i < 4; ++i) {
        const int localPart = VersionPart(local, localCursor);
        const int requiredPart = VersionPart(required, requiredCursor);
        if (localPart != requiredPart) return localPart < requiredPart;
        if (localCursor >= local.size() && requiredCursor >= required.size()) break;
    }
    return false;
}

std::string SafeHttpsUrl(const std::string& value) {
    if (value.size() > 2048 || value.rfind("https://", 0) != 0) return {};
    return value;
}

void NotifyJavaOncePerUser(const QpRemoteNotification& notification) {
    if (notification.id <= 0 || !VM) return;
    JNIEnv* env = GetJNIEnv();
    if (!env) return;
    jclass activityClass = FindClass(env, "com.zodiac.eightballpool.mod.MainActivity");
    if (!activityClass) { if (env->ExceptionCheck()) env->ExceptionClear(); return; }
    jmethodID method = env->GetStaticMethodID(activityClass, "showRemoteNotification", "(ILjava/lang/String;Ljava/lang/String;)V");
    if (!method) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(activityClass);
        return;
    }
    jstring title = env->NewStringUTF(notification.title.c_str());
    jstring body = env->NewStringUTF(notification.body.c_str());
    env->CallStaticVoidMethod(activityClass, method, static_cast<jint>(notification.id), title, body);
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(title);
    env->DeleteLocalRef(body);
    env->DeleteLocalRef(activityClass);
}

bool FetchPanelBody(const std::string& requestUrl, std::string& body) {
    JNIEnv* env = GetJNIEnv();
    if (!env) {
        SetConnectionError("Android HTTPS: unable to attach network thread to Java");
        return false;
    }
    if (env->PushLocalFrame(24) < 0) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        SetConnectionError("Android HTTPS: unable to allocate JNI references");
        return false;
    }

    jclass activityClass = FindClass(env, "com.zodiac.eightballpool.mod.MainActivity");
    if (!activityClass) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->PopLocalFrame(nullptr);
        SetConnectionError("Android HTTPS: MainActivity class not found");
        return false;
    }
    jmethodID fetchMethod = env->GetStaticMethodID(
        activityClass, "fetchRemotePanelSettings", "(Ljava/lang/String;)[B");
    if (!fetchMethod) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->PopLocalFrame(nullptr);
        SetConnectionError("Android HTTPS: fetch method not found");
        return false;
    }
    jstring urlValue = env->NewStringUTF(requestUrl.c_str());
    jbyteArray responseValue = urlValue
        ? static_cast<jbyteArray>(env->CallStaticObjectMethod(activityClass, fetchMethod, urlValue))
        : nullptr;
    if (env->ExceptionCheck() || !responseValue) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->PopLocalFrame(nullptr);
        SetConnectionError("Android HTTPS: Java request failed");
        return false;
    }

    const jsize responseLength = env->GetArrayLength(responseValue);
    if (responseLength < 0 || static_cast<std::size_t>(responseLength) > kMaxResponseBytes) {
        env->PopLocalFrame(nullptr);
        SetConnectionError("Panel response exceeds 512 KB");
        return false;
    }
    body.resize(static_cast<std::size_t>(responseLength));
    if (responseLength > 0) {
        env->GetByteArrayRegion(responseValue, 0, responseLength,
                                reinterpret_cast<jbyte*>(&body[0]));
    }
    const bool readFailed = env->ExceptionCheck();
    if (readFailed) env->ExceptionClear();
    env->PopLocalFrame(nullptr);
    if (readFailed) {
        SetConnectionError("Android HTTPS: unable to read response bytes");
        return false;
    }

    const std::string networkPrefix = "__NETWORK_ERROR__:";
    const std::string statusPrefix = "__HTTP_STATUS__:";
    if (body.rfind(networkPrefix, 0) == 0) {
        SetConnectionError("Android HTTPS: " + body.substr(networkPrefix.size()));
        return false;
    }
    if (body.rfind(statusPrefix, 0) == 0) {
        SetConnectionError("Panel HTTP status: " + body.substr(statusPrefix.size()));
        return false;
    }
    if (body == "__RESPONSE_TOO_LARGE__") {
        SetConnectionError("Panel response exceeds 512 KB");
        return false;
    }
    return true;
}

bool FetchOnce() {
    std::string requestUrl=QP_REMOTE_SETTINGS_URL;
    requestUrl += requestUrl.find('?') == std::string::npos ? "?app_id=" : "&app_id=";
    requestUrl += QP_REMOTE_APP_ID;
    requestUrl += "&client_version=";
    requestUrl += QP_LOCAL_APP_VERSION;
    std::string responseBody;
    if (!FetchPanelBody(requestUrl, responseBody)) return false;

    const json root = json::parse(responseBody, nullptr, false);
    if (root.is_discarded()) {
        SetConnectionError("Panel returned invalid JSON");
        return false;
    }
    if (!Flag(root, "status", false)) {
        SetConnectionError("Panel rejected settings (status=false)");
        return false;
    }
    const json data = root.value("data", json::object());
    if (!data.is_object()) {
        SetConnectionError("Panel JSON is missing an object named data");
        return false;
    }

    QpRemotePanelSnapshot next;
    next.available = true;
    next.appEnabled = Flag(data, "app_enabled", true);
    const bool updateEnabled = Flag(data, "force_update", false);
    next.appName = Text(data.value("app", json::object()), "name");
    next.localVersion = QP_LOCAL_APP_VERSION;

    const json version = data.value("version", json::object());
    next.currentVersion = Text(version, "current");
    next.requiredVersion = Text(version, "required");
    if (next.requiredVersion.empty() && updateEnabled) next.requiredVersion = next.currentVersion;
    // The control panel is authoritative: force_update means show the update page
    // even when the version strings are equal or unavailable.
    next.forceUpdate = updateEnabled;
    next.updateUrl = SafeHttpsUrl(Text(version, "update_url"));
    next.updateMessage = Text(version, "message");
    next.updateSize = Text(version, "size");
    next.updateChangelog = Text(version, "changelog");
    next.updateSha256 = Text(version, "sha256");

    next.noticeTitle = Text(data, "notice_title");
    next.notice = Text(data, "notice");
    const json maintenanceInfo = data.value("maintenance_info", json::object());
    next.maintenance = Flag(data, "maintenance", Flag(maintenanceInfo, "active", false));
    next.maintenanceScheduled = Flag(maintenanceInfo, "scheduled", false);
    next.maintenanceTitle = Text(maintenanceInfo, "title");
    next.maintenanceMessage = Text(maintenanceInfo, "message");
    next.maintenanceProgress = std::max(0, std::min(100, Integer(maintenanceInfo, "progress_percent", 0)));
    next.maintenanceEtaMinutes = Integer(maintenanceInfo, "eta_minutes", -1);
    next.maintenanceStartsAt = Text(maintenanceInfo, "starts_at");
    next.maintenanceEndsAt = Text(maintenanceInfo, "ends_at");
    next.telegramChannel = SafeHttpsUrl(Text(data.value("links", json::object()), "telegram_channel"));

    const json notifications = data.value("notifications", json::array());
    if (notifications.is_array()) {
        for (const auto& item : notifications) {
            if (!item.is_object() || next.notifications.size() >= 10) break;
            QpRemoteNotification notification;
            notification.id = Integer(item, "id", 0);
            notification.title = Text(item, "title");
            notification.body = Text(item, "body");
            notification.type = Text(item, "type");
            if (!notification.title.empty() || !notification.body.empty()) {
                NotifyJavaOncePerUser(notification);
                next.notifications.push_back(std::move(notification));
            }
        }
    }

    {
        std::lock_guard<std::mutex> lock(g_stateMutex);
        g_state = std::move(next);
    }
    return true;
}

void PollWorker() {
    for (;;) {
        g_refreshRequested.store(false);
        FetchOnce(); // Keep the last known good panel state across transient network failures.
        std::unique_lock<std::mutex> lock(g_waitMutex);
        g_waitCondition.wait_for(lock, std::chrono::seconds(kPollSeconds), [] {
            return g_refreshRequested.load();
        });
    }
}
} // namespace

void QpRemotePanelStart() {
    bool expected = false;
    if (!g_started.compare_exchange_strong(expected, true)) return;
    pthread_t t;
    int rc = pthread_create(&t, nullptr, [](void* arg) -> void* {
        PollWorker();
        return nullptr;
    }, nullptr);
    if (rc != 0) {
        SetConnectionError("Unable to start panel polling thread");
        g_started.store(false);
    } else {
        pthread_detach(t);
    }
}

void QpRemotePanelRefreshNow() {
    if (!g_started.load()) {
        QpRemotePanelStart();
        return;
    }
    g_refreshRequested.store(true);
    g_waitCondition.notify_one();
}

QpRemotePanelSnapshot QpGetRemotePanelSnapshot() {
    std::lock_guard<std::mutex> lock(g_stateMutex);
    return g_state;
}
