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

#include "tasks/generic/FirstFrameReceived.h"
#include "RialtoServerLogging.h"
#include "rdk_perf.h"
#include "TypeConverters.h"

namespace firebolt::rialto::server::tasks::generic
{
FirstFrameReceived::FirstFrameReceived(GenericPlayerContext &context, IGstGenericPlayerPrivate &player,
                                       IGstGenericPlayerClient *client, MediaSourceType sourceType)
    : m_context{context}, m_player{player}, m_gstPlayerClient{client}, m_sourceType{sourceType}
{
    RIALTO_SERVER_LOG_DEBUG("Constructing FirstFrameReceived");
}

FirstFrameReceived::~FirstFrameReceived()
{
    RIALTO_SERVER_LOG_DEBUG("FirstFrameReceived finished");
}

void FirstFrameReceived::execute() const
{
    RDKPerf perf("WorkerThreadTask::GstGenericPlayer::FirstFrameReceived");
    RIALTO_SERVER_LOG_WARN("Executing FirstFrameReceived for %s source", common::convertMediaSourceType(m_sourceType));

    if (m_gstPlayerClient)
    {
        m_gstPlayerClient->notifyFirstFrameReceived(m_sourceType);
    }
}
} // namespace firebolt::rialto::server::tasks::generic
