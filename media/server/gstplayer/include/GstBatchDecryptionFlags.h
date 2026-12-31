/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2026 Sky UK
 * Copyright 2026 Liberty Global Service B.V.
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

#ifndef FIREBOLT_RIALTO_SERVER_GST_BATCH_DECRYPTION_FLAGS_H_
#define FIREBOLT_RIALTO_SERVER_GST_BATCH_DECRYPTION_FLAGS_H_

#include <gst/gst.h>

namespace firebolt::rialto::server
{
/**
 * @brief Marks the last buffer of the data received from the client in one haveData call.
 *
 * The batch decryptor decrypts the buffers accumulated so far when it receives a buffer with this flag
 * and clears the flag before pushing the buffer downstream. The flag travels in-band with the buffers,
 * so unlike an event sent to the appsrc, it cannot overtake buffers still queued in the appsrc.
 */
constexpr GstBufferFlags kBatchEndBufferFlag{GST_BUFFER_FLAG_LAST};
} // namespace firebolt::rialto::server

#endif // FIREBOLT_RIALTO_SERVER_GST_BATCH_DECRYPTION_FLAGS_H_
