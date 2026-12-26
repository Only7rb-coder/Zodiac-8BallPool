#pragma once

#include <string>
#include <vector>

struct QpRemoteNotification {
    int id = 0;
    std::string title;
    std::string body;
    std::string type;
};

struct QpRemotePanelSnapshot {
    // false until the first valid server response is received.
    bool available = false;
    bool appEnabled = true;
    bool maintenance = false;
    bool forceUpdate = false;
    bool maintenanceScheduled = false;
    int maintenanceProgress = 0;
    int maintenanceEtaMinutes = -1;
    std::string appName;
    std::string currentVersion;
    std::string localVersion;
    std::string requiredVersion;
    std::string updateUrl;
    std::string updateMessage;
    std::string updateSize;
    std::string updateChangelog;
    std::string updateSha256;
    std::string noticeTitle;
    std::string notice;
    std::string maintenanceTitle;
    std::string maintenanceMessage;
    std::string maintenanceStartsAt;
    std::string maintenanceEndsAt;
    std::string telegramChannel;
    std::string connectionError;
    std::vector<QpRemoteNotification> notifications;
};

// Starts one detached polling worker. Safe to call repeatedly.
void QpRemotePanelStart();
// Requests an immediate refresh without blocking the UI/render thread.
void QpRemotePanelRefreshNow();
// Returns a thread-safe copy of the most recently received settings.
QpRemotePanelSnapshot QpGetRemotePanelSnapshot();
