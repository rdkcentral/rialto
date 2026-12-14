#
# If not stated otherwise in this file or this component's LICENSE file the
# following copyright and licenses apply:
#
# Copyright 2022 Sky UK
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#

set( CMAKE_CXX_STANDARD 17 )

set( CMAKE_CXX_STANDARD_REQUIRED ON )
include( CheckCXXCompilerFlag )

add_library(
        RialtoPlayerPublic
        INTERFACE
    )

target_include_directories(
        RialtoPlayerPublic
        INTERFACE
        $<TARGET_PROPERTY:RialtoClientIpcImpl,INTERFACE_INCLUDE_DIRECTORIES>
        include
    )

set (
        RIALTO_PLAYER_PUBLIC_HEADERS
        include/ControlCommon.h
        include/IClientLogControl.h
        include/IClientLogHandler.h
        include/IControl.h
        include/IControlClient.h
		include/IMediaCapabilities.h
        include/IMediaKeys.h
        include/IMediaKeysCapabilities.h
        include/IMediaKeysClient.h
        include/IMediaPipeline.h
        include/IMediaPipelineCapabilities.h
        include/IMediaPipelineClient.h
        include/IWebAudioPlayer.h
        include/IWebAudioPlayerClient.h
        include/MediaCommon.h
)

install (
        FILES  ${RIALTO_PLAYER_PUBLIC_HEADERS}
        DESTINATION  ${CMAKE_INSTALL_INCLUDEDIR}/rialto
)

add_library( RialtoPlayerDefaults
    SHARED

    source/ControlClientDefaults.cpp
    source/MediaKeysClientDefaults.cpp
)

target_include_directories(
    RialtoPlayerDefaults

    PUBLIC
    include

)

set_target_properties(
RialtoPlayerDefaults
PROPERTIES LINK_FLAGS "-Wl,--unresolved-symbols=report-all"
            SOVERSION  ${PROJECT_VERSION_MAJOR}
            VERSION    ${CMAKE_PROJECT_VERSION}
)

set (
        RIALTO_PLAYER_DEFAULTS_HEADERS
        include/ControlClientDefaults.h
        include/MediaKeysClientDefaults.h
)

install (
        FILES  ${RIALTO_PLAYER_DEFAULTS_HEADERS}
        DESTINATION  ${CMAKE_INSTALL_INCLUDEDIR}/rialto
)

include( GNUInstallDirs )

install( TARGETS RialtoPlayerDefaults LIBRARY
         DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

add_library(
        RialtoPlayerPublicMocks
        INTERFACE
    )

target_include_directories(
        RialtoPlayerPublicMocks

        INTERFACE
        tests/mocks
    )
