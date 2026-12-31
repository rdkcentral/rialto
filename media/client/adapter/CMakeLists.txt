#
# If not stated otherwise in this file or this component's LICENSE file the
# following copyright and licenses apply:
#
# Copyright 2026 Sky UK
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

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)

set( CMAKE_CXX_STANDARD_REQUIRED ON )
include( CheckCCompilerFlag )
include( CheckCXXCompilerFlag )

set(LIB_RIALTO_CLIENT_ADAPTER_SOURCES
        source/GLVideoFrameAdapter.cpp
        )

add_library( RialtoAdapter
        SHARED
        ${LIB_RIALTO_CLIENT_ADAPTER_SOURCES}

)

target_include_directories(
        RialtoAdapter

        PUBLIC
        ${PROJECT_SOURCE_DIR}/include
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/public>
        $<BUILD_INTERFACE:$<TARGET_PROPERTY:RialtoPlayerPublic,INTERFACE_INCLUDE_DIRECTORIES>>
        $<INSTALL_INTERFACE:include/rialto>

        PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include

        )

set_target_properties(
        RialtoAdapter
        PROPERTIES LINK_FLAGS "-Wl,--unresolved-symbols=report-all"
                   SOVERSION  ${PROJECT_VERSION_MAJOR}
                   VERSION    ${CMAKE_PROJECT_VERSION}
        )

target_link_libraries(
        RialtoAdapter

        PRIVATE
        RialtoPlayerCommon
        RialtoCommon
        )

include( GNUInstallDirs )

install( TARGETS RialtoAdapter LIBRARY
         DESTINATION ${CMAKE_INSTALL_LIBDIR}
        )

install( FILES public/AdapterCommon.h
        public/IGLVideoFrameAdapter.h
        public/IVulkanVideoFrameAdapter.h
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/rialto
        )
