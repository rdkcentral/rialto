/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2024 Sky UK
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

#ifndef FIREBOLT_RIALTO_SERVER_SQOEEE_COLLECTOR_H_
#define FIREBOLT_RIALTO_SERVER_SQOEEE_COLLECTOR_H_

#include <string>

namespace firebolt::rialto::server::sqoeee
{
/**
 * @brief Get the application ID from the ESSRMGR_APPID environment variable, as read by the resource manager.
 */
std::string getAppIdFromEnvironment();

/**
 * @brief Report that a media pipeline was created.
 *
 * Non-blocking. Does nothing when built without RIALTO_ENABLE_SQOEEE.
 */
void reportMediaPipelineCreate(const std::string &appId, const std::string &resolution, bool lowLatency,
                               bool dolbyVision, const std::string &audioFormat);

/**
 * @brief Report that a media pipeline was destroyed.
 *
 * Non-blocking. Does nothing when built without RIALTO_ENABLE_SQOEEE.
 */
void reportMediaPipelineDestroy(const std::string &appId);

/**
 * @brief Report that the first video frame was received by a media pipeline.
 *
 * Non-blocking. Does nothing when built without RIALTO_ENABLE_SQOEEE.
 */
void reportFirstFrameReceived(const std::string &appId);
} // namespace firebolt::rialto::server::sqoeee

#endif // FIREBOLT_RIALTO_SERVER_SQOEEE_COLLECTOR_H_
