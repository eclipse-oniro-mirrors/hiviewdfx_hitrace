/*
 * Copyright (C) 2025 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "trace_source_factory.h"

#include <cerrno>
#include <fcntl.h>
#include <hilog/log.h>
#include <string>
#include <unistd.h>

#include "common_utils.h"
#include "trace_file_utils.h"

namespace OHOS {
namespace HiviewDFX {
namespace Hitrace {
namespace {
#ifdef LOG_DOMAIN
#undef LOG_DOMAIN
#define LOG_DOMAIN 0xD002D33
#endif
#ifdef LOG_TAG
#undef LOG_TAG
#define LOG_TAG "HitraceSource"
#endif
#ifndef O_UNCACHE
#define O_UNCACHE 0x40000000
#endif

bool UpdateFileFd(const std::string& traceFile, SmartFd& fd)
{
    std::string path = CanonicalizeSpecPath(traceFile.c_str());
    if (path.empty()) {
        HILOG_ERROR(LOG_CORE, "TraceSource: canonicalize %{public}s failed.", traceFile.c_str());
        return false;
    }
    const auto dirEnd = path.find_last_of('/');
    if (dirEnd == std::string::npos || dirEnd + 1 >= path.size()) {
        HILOG_ERROR(LOG_CORE, "TraceSource: invalid trace path %{public}s.", path.c_str());
        return false;
    }
    const std::string dirPath = (dirEnd == 0) ? "/" : path.substr(0, dirEnd);
    const std::string fileName = path.substr(dirEnd + 1);
    // Pin the validated parent directory with a dir fd, then open the file
    // relative to it so the path cannot be swapped between check and use.
    // O_PATH needs only search permission on the directory, not read access.
    SmartFd dirFd(open(dirPath.c_str(), O_PATH | O_DIRECTORY | O_CLOEXEC));
    if (!dirFd) {
        HILOG_ERROR(LOG_CORE, "TraceSource: open dir %{public}s failed, errno(%{public}d).", dirPath.c_str(), errno);
        return false;
    }
    constexpr auto mode = 0644; // 0644 : -rw-r--r--
    constexpr auto openFlags = O_CREAT | O_WRONLY | O_TRUNC | O_UNCACHE | O_NOFOLLOW | O_CLOEXEC;
    SmartFd newFd(openat(dirFd.GetFd(), fileName.c_str(), openFlags, mode));
    if (!newFd) {
        HILOG_ERROR(LOG_CORE, "TraceSource: openat %{public}s failed, traceFile(%{public}s), errno(%{public}d).",
            fileName.c_str(), traceFile.c_str(), errno);
        return false;
    }
    fd = std::move(newFd);
    return true;
}
}

ITraceSourceFactory::ITraceSourceFactory(const std::string& traceFilePath, bool isUserTrace)
    : traceFilePath_(traceFilePath), isUserTrace_(isUserTrace)
{
    if (traceFilePath.empty()) {
        return;
    }
    if (!UpdateFileFd(traceFilePath, traceFileFd_)) {
        return;
    }
    SetTraceSourceXattr(traceFilePath_, isUserTrace_, traceFileFd_.GetFd());
}

const std::string& ITraceSourceFactory::GetTraceFilePath()
{
    return traceFilePath_;
}

bool ITraceSourceFactory::UpdateTraceFile(const std::string& traceFilePath)
{
    if (!UpdateFileFd(traceFilePath, traceFileFd_)) {
        return false;
    }
    traceFilePath_ = traceFilePath;
    SetTraceSourceXattr(traceFilePath_, isUserTrace_, traceFileFd_.GetFd());
    return true;
}

TraceSourceLinuxFactory::TraceSourceLinuxFactory(const std::string& traceFilePath, bool isUserTrace)
    : ITraceSourceFactory(traceFilePath, isUserTrace) {}

std::unique_ptr<ITraceFileHdrContent> TraceSourceLinuxFactory::GetTraceFileHeader()
{
    return std::make_unique<TraceFileHdrLinux>(traceFileFd_.GetFd(), traceFilePath_);
}

std::unique_ptr<TraceBaseInfoContent> TraceSourceLinuxFactory::GetTraceBaseInfo()
{
    return std::make_unique<TraceBaseInfoContent>(traceFileFd_.GetFd(), traceFilePath_, false);
}

std::unique_ptr<ITraceCpuRawContent> TraceSourceLinuxFactory::GetTraceCpuRaw(const TraceDumpRequest& request)
{
    return std::make_unique<TraceCpuRawLinux>(traceFileFd_.GetFd(), traceFilePath_, request);
}

std::unique_ptr<ITraceHeaderPageContent> TraceSourceLinuxFactory::GetTraceHeaderPage()
{
    return std::make_unique<TraceHeaderPageLinux>(traceFileFd_.GetFd(), traceFilePath_);
}

std::unique_ptr<ITracePrintkFmtContent> TraceSourceLinuxFactory::GetTracePrintkFmt()
{
    return std::make_unique<TracePrintkFmtLinux>(traceFileFd_.GetFd(), traceFilePath_);
}

std::unique_ptr<TraceEventFmtContent> TraceSourceLinuxFactory::GetTraceEventFmt()
{
    return std::make_unique<TraceEventFmtContent>(traceFileFd_.GetFd(), traceFilePath_, false);
}

std::unique_ptr<TraceCmdLinesContent> TraceSourceLinuxFactory::GetTraceCmdLines()
{
    return std::make_unique<TraceCmdLinesContent>(traceFileFd_.GetFd(), traceFilePath_, false);
}

std::unique_ptr<TraceTgidsContent> TraceSourceLinuxFactory::GetTraceTgids()
{
    return std::make_unique<TraceTgidsContent>(traceFileFd_.GetFd(), traceFilePath_, false);
}

std::unique_ptr<ITraceCpuRawRead> TraceSourceLinuxFactory::GetTraceCpuRawRead(const TraceDumpRequest& request)
{
    return std::make_unique<TraceCpuRawReadLinux>(request);
}

std::unique_ptr<ITraceCpuRawWrite> TraceSourceLinuxFactory::GetTraceCpuRawWrite(const uint64_t taskId)
{
    return std::make_unique<TraceCpuRawWriteLinux>(traceFileFd_.GetFd(), traceFilePath_, taskId);
}

TraceSourceHMFactory::TraceSourceHMFactory(const std::string& traceFilePath, bool isUserTrace)
    : ITraceSourceFactory(traceFilePath, isUserTrace) {}

std::unique_ptr<ITraceFileHdrContent> TraceSourceHMFactory::GetTraceFileHeader()
{
    return std::make_unique<TraceFileHdrHM>(traceFileFd_.GetFd(), traceFilePath_);
}

std::unique_ptr<TraceBaseInfoContent> TraceSourceHMFactory::GetTraceBaseInfo()
{
    return std::make_unique<TraceBaseInfoContent>(traceFileFd_.GetFd(), traceFilePath_, true);
}

std::unique_ptr<ITraceCpuRawContent> TraceSourceHMFactory::GetTraceCpuRaw(const TraceDumpRequest& request)
{
    return std::make_unique<TraceCpuRawHM>(traceFileFd_.GetFd(), traceFilePath_, request);
}

std::unique_ptr<ITraceHeaderPageContent> TraceSourceHMFactory::GetTraceHeaderPage()
{
    return std::make_unique<TraceHeaderPageHM>(traceFileFd_.GetFd(), traceFilePath_);
}

std::unique_ptr<ITracePrintkFmtContent> TraceSourceHMFactory::GetTracePrintkFmt()
{
    return std::make_unique<TracePrintkFmtHM>(traceFileFd_.GetFd(), traceFilePath_);
}

std::unique_ptr<TraceEventFmtContent> TraceSourceHMFactory::GetTraceEventFmt()
{
    return std::make_unique<TraceEventFmtContent>(traceFileFd_.GetFd(), traceFilePath_, true);
}

std::unique_ptr<TraceCmdLinesContent> TraceSourceHMFactory::GetTraceCmdLines()
{
    return std::make_unique<TraceCmdLinesContent>(traceFileFd_.GetFd(), traceFilePath_, true);
}

std::unique_ptr<TraceTgidsContent> TraceSourceHMFactory::GetTraceTgids()
{
    return std::make_unique<TraceTgidsContent>(traceFileFd_.GetFd(), traceFilePath_, true);
}

std::unique_ptr<ITraceCpuRawRead> TraceSourceHMFactory::GetTraceCpuRawRead(const TraceDumpRequest& request)
{
    return std::make_unique<TraceCpuRawReadHM>(request);
}

std::unique_ptr<ITraceCpuRawWrite> TraceSourceHMFactory::GetTraceCpuRawWrite(const uint64_t taskId)
{
    return std::make_unique<TraceCpuRawWriteHM>(traceFileFd_.GetFd(), traceFilePath_, taskId);
}
} // namespace Hitrace
} // namespace HiviewDFX
} // namespace OHOS