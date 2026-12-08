/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2026 Sky UK
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "WebAudioWriteDiagnostics.h"
#include "RialtoServerLogging.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

namespace
{
constexpr int64_t kSlowWebAudioWriteThresholdMs{20};

double toMs(std::chrono::steady_clock::duration duration)
{
    return std::chrono::duration<double, std::milli>(duration).count();
}

double nsToMs(uint64_t ns)
{
    return static_cast<double>(ns) / 1000000.0;
}

std::string readSmallFile(const std::string &path)
{
    std::ifstream file{path};
    if (!file)
    {
        return {};
    }
    std::stringstream content;
    content << file.rdbuf();
    std::string result{content.str()};
    while (!result.empty() && (result.back() == '\n' || result.back() == ' '))
    {
        result.pop_back();
    }
    return result;
}

bool fileExists(const std::string &path)
{
    return access(path.c_str(), R_OK) == 0;
}

std::string toSingleLine(std::string text)
{
    for (size_t pos = text.find('\n'); pos != std::string::npos; pos = text.find('\n', pos))
    {
        text.replace(pos, 1, "; ");
    }
    return text;
}

bool dirExists(const std::string &path)
{
    struct stat info{};
    return (stat(path.c_str(), &info) == 0) && S_ISDIR(info.st_mode);
}

bool hasCommaSeparatedItem(const std::string &list, const std::string &item)
{
    std::stringstream items{list};
    std::string current;
    while (std::getline(items, current, ','))
    {
        if (current == item)
        {
            return true;
        }
    }
    return false;
}

/**
 * @brief A cgroup filesystem mount, from /proc/self/mountinfo.
 */
struct CgroupMount
{
    std::string root;         // Path of the mount's root within the cgroup hierarchy
    std::string mountPoint;   // Where it is mounted
    std::string fsType;       // cgroup (v1) or cgroup2
    std::string superOptions; // For v1: the controllers, e.g. "rw,cpu,cpuacct"
};

std::vector<CgroupMount> readCgroupMounts()
{
    // Format: "<id> <parent> <major:minor> <root> <mount point> <options> [optional fields...] - <fs type> <source>
    // <super options>"
    std::vector<CgroupMount> mounts;
    std::ifstream mountInfo{"/proc/self/mountinfo"};
    std::string line;
    while (std::getline(mountInfo, line))
    {
        const size_t kSeparator{line.find(" - ")};
        if (kSeparator == std::string::npos)
        {
            continue;
        }
        std::stringstream left{line.substr(0, kSeparator)};
        std::stringstream right{line.substr(kSeparator + 3)};
        std::string id, parent, device, root, mountPoint, fsType, source, superOptions;
        if (!(left >> id >> parent >> device >> root >> mountPoint) || !(right >> fsType >> source >> superOptions))
        {
            continue;
        }
        if (fsType == "cgroup" || fsType == "cgroup2")
        {
            mounts.push_back(CgroupMount{root, mountPoint, fsType, superOptions});
        }
    }
    return mounts;
}

/**
 * @brief Directory of a cgroup inside a mount: the mount point plus the cgroup path relative to the mount's root.
 */
std::string cgroupDirInMount(const CgroupMount &mount, const std::string &cgroupPath)
{
    std::string relative{cgroupPath};
    const bool kUnderRoot{relative.compare(0, mount.root.size(), mount.root) == 0 &&
                          (relative.size() == mount.root.size() || relative[mount.root.size()] == '/')};
    if (mount.root != "/" && kUnderRoot)
    {
        relative = relative.substr(mount.root.size());
    }
    if (relative == "/")
    {
        relative.clear();
    }
    return mount.mountPoint + relative;
}

std::string listDir(const std::string &path)
{
    DIR *dir = opendir(path.c_str());
    if (!dir)
    {
        return "<cannot open: " + std::string(strerror(errno)) + ">";
    }
    std::vector<std::string> names;
    while (struct dirent *entry = readdir(dir))
    {
        const std::string kName{entry->d_name};
        if (kName != "." && kName != "..")
        {
            names.push_back(kName);
        }
    }
    closedir(dir);
    std::sort(names.begin(), names.end());
    std::string result;
    for (const auto &kName : names)
    {
        result += (result.empty() ? "" : " ") + kName;
    }
    return result.empty() ? "<empty>" : result;
}

/**
 * @brief Logs a possibly long text in parts that fit the log message buffer.
 */
void logLongText(const char *what, const std::string &text)
{
    constexpr size_t kChunk{300};
    const size_t kParts{std::max<size_t>(1, (text.size() + kChunk - 1) / kChunk)};
    for (size_t part = 0; part < kParts; ++part)
    {
        RIALTO_SERVER_LOG_MIL("WebAudio diagnostics: %s (%zu/%zu): %s", what, part + 1, kParts,
                              text.substr(part * kChunk, kChunk).c_str());
    }
}

/**
 * @brief Reads a /proc or cgroup file again from the start into buf, through a descriptor kept open.
 */
bool rereadFd(int fd, char *buf, size_t size)
{
    if (fd < 0)
    {
        return false;
    }
    ssize_t length = pread(fd, buf, size - 1, 0);
    if (length <= 0)
    {
        return false;
    }
    buf[length] = '\0';
    return true;
}

bool findKeyValue(const char *text, const char *key, uint64_t &value)
{
    const size_t kKeyLength{strlen(key)};
    const char *pos = text;
    while ((pos = strstr(pos, key)) != nullptr)
    {
        const bool kAtLineStart{pos == text || *(pos - 1) == '\n'};
        if (kAtLineStart && pos[kKeyLength] == ' ')
        {
            value = strtoull(pos + kKeyLength + 1, nullptr, 10);
            return true;
        }
        pos += kKeyLength;
    }
    return false;
}
} // namespace

namespace firebolt::rialto::server
{
WebAudioWriteDiagnostics::WebAudioWriteDiagnostics()
{
    openCgroupCpuStat();
}

WebAudioWriteDiagnostics::~WebAudioWriteDiagnostics()
{
    if (m_workerStatFd >= 0)
    {
        close(m_workerStatFd);
    }
    if (m_cgroupStatFd >= 0)
    {
        close(m_cgroupStatFd);
    }
}

void WebAudioWriteDiagnostics::openCgroupCpuStat()
{
    // Find the cgroup of this process for the cpu controller (cgroup v1 "N:cpu,cpuacct:/path" or v2 "0::/path")
    std::ifstream cgroupFile{"/proc/self/cgroup"};
    std::string line;
    std::vector<std::string> candidateDirs;
    std::string cgroupFileContent;
    std::string cpuCgroupPathV1;
    std::string cgroupPathV2;
    bool hasCpuCgroupV1{false};
    bool hasCgroupV2{false};
    while (std::getline(cgroupFile, line))
    {
        cgroupFileContent += (cgroupFileContent.empty() ? "" : " | ") + line;
        const size_t kFirstColon{line.find(':')};
        const size_t kSecondColon{line.find(':', kFirstColon + 1)};
        if (kFirstColon == std::string::npos || kSecondColon == std::string::npos)
        {
            continue;
        }
        const std::string kControllers{line.substr(kFirstColon + 1, kSecondColon - kFirstColon - 1)};
        std::string path{line.substr(kSecondColon + 1)};
        if (kControllers.empty())
        {
            cgroupPathV2 = path;
            hasCgroupV2 = true;
        }
        else if (hasCommaSeparatedItem(kControllers, "cpu"))
        {
            cpuCgroupPathV1 = path;
            hasCpuCgroupV1 = true;
        }
        if (path == "/")
        {
            path.clear();
        }
        if (kControllers.empty())
        {
            // cgroup v2
            candidateDirs.push_back("/sys/fs/cgroup" + path);
            candidateDirs.push_back("/sys/fs/cgroup");
            continue;
        }
        std::stringstream controllerList{kControllers};
        std::string controller;
        while (std::getline(controllerList, controller, ','))
        {
            if (controller == "cpu")
            {
                candidateDirs.push_back("/sys/fs/cgroup/" + kControllers + path);
                candidateDirs.push_back("/sys/fs/cgroup/cpu" + path);
                candidateDirs.push_back("/sys/fs/cgroup/cpu,cpuacct" + path);
                // Inside a container with a cgroup namespace the own cgroup can be the mount root
                candidateDirs.push_back("/sys/fs/cgroup/" + kControllers);
                candidateDirs.push_back("/sys/fs/cgroup/cpu");
                break;
            }
        }
    }

    // Resolve the directory properly from the mounts: inside a container the hierarchy can be mounted elsewhere, or
    // with a root other than "/"
    const std::vector<CgroupMount> kMounts{readCgroupMounts()};
    for (const auto &kMount : kMounts)
    {
        if (kMount.fsType == "cgroup" && hasCpuCgroupV1 && hasCommaSeparatedItem(kMount.superOptions, "cpu"))
        {
            candidateDirs.push_back(cgroupDirInMount(kMount, cpuCgroupPathV1));
            candidateDirs.push_back(kMount.mountPoint);
        }
        else if (kMount.fsType == "cgroup2" && hasCgroupV2)
        {
            candidateDirs.push_back(cgroupDirInMount(kMount, cgroupPathV2));
            candidateDirs.push_back(kMount.mountPoint);
        }
    }

    // Drop duplicates, keeping the order
    std::vector<std::string> uniqueDirs;
    for (const auto &kDir : candidateDirs)
    {
        if (std::find(uniqueDirs.begin(), uniqueDirs.end(), kDir) == uniqueDirs.end())
        {
            uniqueDirs.push_back(kDir);
        }
    }
    candidateDirs.swap(uniqueDirs);

    for (const auto &kDir : candidateDirs)
    {
        const std::string kStatPath{kDir + "/cpu.stat"};
        if (!fileExists(kStatPath))
        {
            continue;
        }
        m_cgroupStatFd = open(kStatPath.c_str(), O_RDONLY | O_CLOEXEC);
        if (m_cgroupStatFd < 0)
        {
            continue;
        }
        char buf[512];
        uint64_t value{0};
        m_cgroupStatInUsec = rereadFd(m_cgroupStatFd, buf, sizeof(buf)) && findKeyValue(buf, "throttled_usec", value);

        std::string quota;
        if (fileExists(kDir + "/cpu.max"))
        {
            quota = "cpu.max='" + readSmallFile(kDir + "/cpu.max") + "', cpu.weight='" +
                    readSmallFile(kDir + "/cpu.weight") + "'";
        }
        else
        {
            quota = "cpu.cfs_quota_us='" + readSmallFile(kDir + "/cpu.cfs_quota_us") + "', cpu.cfs_period_us='" +
                    readSmallFile(kDir + "/cpu.cfs_period_us") + "', cpu.shares='" +
                    readSmallFile(kDir + "/cpu.shares") + "'";
        }
        RIALTO_SERVER_LOG_MIL("WebAudio diagnostics: cgroup cpu dir '%s', %s, cpu.stat: %s", kDir.c_str(),
                              quota.c_str(), toSingleLine(readSmallFile(kStatPath)).c_str());
        return;
    }
    RIALTO_SERVER_LOG_MIL("WebAudio diagnostics: cgroup cpu.stat not found, throttling will not be reported");

    // Fallback: log what is there, so that the right place (or the reason it is missing) can be found from the logs
    logLongText("/proc/self/cgroup", cgroupFileContent.empty() ? "<empty or unreadable>" : cgroupFileContent);
    std::string mountsText;
    for (const auto &kMount : kMounts)
    {
        mountsText += (mountsText.empty() ? "" : " | ") + kMount.mountPoint + " (" + kMount.fsType + ", root " +
                      kMount.root + ", " + kMount.superOptions + ")";
    }
    logLongText("cgroup mounts", mountsText.empty() ? "<none visible>" : mountsText);
    std::string triedText;
    for (const auto &kDir : candidateDirs)
    {
        triedText += (triedText.empty() ? "" : " | ") + kDir + (dirExists(kDir) ? " (exists, no cpu.stat)" : " (missing)");
    }
    logLongText("cgroup dirs tried", triedText.empty() ? "<none>" : triedText);
    for (const auto &kDir : candidateDirs)
    {
        if (dirExists(kDir) && kDir != "/sys/fs/cgroup")
        {
            logLongText(("contents of " + kDir).c_str(), listDir(kDir));
            break;
        }
    }
    logLongText("contents of /sys/fs/cgroup", listDir("/sys/fs/cgroup"));
}

bool WebAudioWriteDiagnostics::readWorkerStat(pid_t workerThreadId, Snapshot &snapshot)
{
    if (workerThreadId <= 0)
    {
        return false;
    }
    if (m_workerStatTid != workerThreadId)
    {
        if (m_workerStatFd >= 0)
        {
            close(m_workerStatFd);
        }
        char path[64];
        snprintf(path, sizeof(path), "/proc/self/task/%d/schedstat", static_cast<int>(workerThreadId));
        m_workerStatFd = open(path, O_RDONLY | O_CLOEXEC);
        m_workerStatTid = workerThreadId;
        if (m_workerStatFd < 0)
        {
            RIALTO_SERVER_LOG_MIL("WebAudio diagnostics: cannot open %s, worker scheduling will not be reported", path);
        }
    }
    char buf[128];
    if (!rereadFd(m_workerStatFd, buf, sizeof(buf)))
    {
        return false;
    }
    // Format: <time on CPU ns> <time runnable but waiting ns> <number of timeslices>
    unsigned long long onCpuNs{0};
    unsigned long long runDelayNs{0};
    if (sscanf(buf, "%llu %llu", &onCpuNs, &runDelayNs) != 2)
    {
        return false;
    }
    snapshot.workerOnCpuNs = onCpuNs;
    snapshot.workerRunDelayNs = runDelayNs;
    return true;
}

bool WebAudioWriteDiagnostics::readCgroupStat(Snapshot &snapshot)
{
    char buf[512];
    if (!rereadFd(m_cgroupStatFd, buf, sizeof(buf)))
    {
        return false;
    }
    uint64_t throttled{0};
    if (!findKeyValue(buf, "nr_throttled", snapshot.cgroupNrThrottled) ||
        !findKeyValue(buf, m_cgroupStatInUsec ? "throttled_usec" : "throttled_time", throttled))
    {
        return false;
    }
    snapshot.cgroupThrottledNs = m_cgroupStatInUsec ? throttled * 1000 : throttled;
    return true;
}

WebAudioWriteDiagnostics::Snapshot WebAudioWriteDiagnostics::take(pid_t workerThreadId)
{
    Snapshot snapshot;
    snapshot.hasWorkerStat = readWorkerStat(workerThreadId, snapshot);
    snapshot.hasCgroupStat = readCgroupStat(snapshot);
    snapshot.time = std::chrono::steady_clock::now();
    return snapshot;
}

void WebAudioWriteDiagnostics::logIfSlow(const Snapshot &before, const Snapshot &after, const WriteBufferTiming &timing,
                                         bool completed, uint32_t requestedBytes, uint32_t writtenBytes)
{
    const double kTotalMs{toMs(after.time - before.time)};
    if (kTotalMs < kSlowWebAudioWriteThresholdMs)
    {
        return;
    }

    char workerSched[96] = "n/a";
    if (before.hasWorkerStat && after.hasWorkerStat)
    {
        snprintf(workerSched, sizeof(workerSched), "runnable but not running %.1f ms, on CPU %.1f ms",
                 nsToMs(after.workerRunDelayNs - before.workerRunDelayNs),
                 nsToMs(after.workerOnCpuNs - before.workerOnCpuNs));
    }
    char cgroup[96] = "n/a";
    if (before.hasCgroupStat && after.hasCgroupStat)
    {
        snprintf(cgroup, sizeof(cgroup), "throttled %" PRIu64 " time(s), %.1f ms",
                 after.cgroupNrThrottled - before.cgroupNrThrottled,
                 nsToMs(after.cgroupThrottledNs - before.cgroupThrottledNs));
    }

    if (!completed)
    {
        RIALTO_SERVER_LOG_MIL("WebAudio write stall: timed out after %.1f ms (requested %u bytes). Worker during the "
                              "call: %s. Cgroup during the call: %s",
                              kTotalMs, requestedBytes, workerSched, cgroup);
        return;
    }

    RIALTO_SERVER_LOG_MIL("WebAudio write stall: %.1f ms (requested %u bytes, wrote %u). Task started %.1f ms after "
                          "the request and ran %.1f ms (position and level query %.1f, alloc %.1f, copy %.1f, push "
                          "%.1f); writer woke %.1f ms after the task finished. Worker during the call: %s. Cgroup during the call: %s",
                          kTotalMs, requestedBytes, writtenBytes, toMs(timing.taskStart - before.time),
                          toMs(timing.notified - timing.taskStart), toMs(timing.levelQueried - timing.taskStart),
                          toMs(timing.allocated - timing.levelQueried), toMs(timing.filled - timing.allocated),
                          toMs(timing.pushed - timing.filled), toMs(after.time - timing.notified), workerSched, cgroup);
}
} // namespace firebolt::rialto::server
