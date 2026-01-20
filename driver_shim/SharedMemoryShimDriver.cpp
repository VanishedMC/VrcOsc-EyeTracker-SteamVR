// MIT License
//
// Copyright(c) 2025 Matthieu Bucchianeri
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#include "pch.h"

#include "ShimDriverManager.h"
#include "DetourUtils.h"
#include "Tracing.h"

#include "shared_memory.hpp"

extern SharedState* map_shared_memory();

namespace {
    using namespace driver_shim;

    struct EyeTrackerNotSupportedException : public std::exception {
        const char* what() const throw() {
            return "Eye tracker is not supported";
        }
    };

    struct SharedMemoryShimDriver : public vr::ITrackedDeviceServerDriver {
        SharedMemoryShimDriver(vr::ITrackedDeviceServerDriver* shimmedDevice) : m_shimmedDevice(shimmedDevice) {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local, "SharedMemoryShimDriver_Ctor");

            // TODO: Add any early initialization here if needed.

            // TODO: Add capabilities detection (if not already done in Driver::Init() earlier) and throw
            // EyeTrackerNotSupportedException to skip shimming when capabilities are not available.

            TraceLoggingWriteStop(local, "SharedMemoryShimDriver_Ctor");
        }

        vr::EVRInitError Activate(uint32_t unObjectId) override {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local, "SharedMemoryShimDriver_Activate", TLArg(unObjectId, "ObjectId"));

            // Activate the real device driver.
            m_shimmedDevice->Activate(unObjectId);

            m_deviceIndex = unObjectId;

            const vr::PropertyContainerHandle_t container =
                vr::VRProperties()->TrackedDeviceToPropertyContainer(m_deviceIndex);

            // Advertise supportsEyeGazeInteraction.
            vr::VRProperties()->SetBoolProperty(container, vr::Prop_SupportsXrEyeGazeInteraction_Bool, true);

            // Create the input component for the eye gaze. It must have the path /eyetracking and nothing else!
            vr::VRDriverInput()->CreateEyeTrackingComponent(container, "/eyetracking", &m_eyeTrackingComponent);
            TraceLoggingWriteTagged(
                local, "SharedMemoryShimDriver_Activate", TLArg(m_eyeTrackingComponent, "EyeTrackingComponent"));
            DriverLog("Eye Gaze Component: %lld", m_eyeTrackingComponent);

            // Schedule updates in a background thread.
            m_active = true;
            m_updateThread = std::thread(&SharedMemoryShimDriver::UpdateThread, this);

            TraceLoggingWriteStop(local, "SharedMemoryShimDriver_Activate");

            return vr::VRInitError_None;
        }
        
                void Deactivate() override {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local, "SharedMemoryShimDriver_Deactivate", TLArg(m_deviceIndex, "ObjectId"));

            if (m_active.exchange(false)) {
                m_updateThread.join();
            }

            m_deviceIndex = vr::k_unTrackedDeviceIndexInvalid;

            m_shimmedDevice->Deactivate();

            DriverLog("Deactivated device shimmed with SharedMemoryShimDriver");

            TraceLoggingWriteStop(local, "SharedMemoryShimDriver_Deactivate");
        }

        void UpdateThread() {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local, "SharedMemoryShimDriver_UpdateThread");

            DriverLog("Hello from SharedMemoryShimDriver::UpdateThread");
            SetThreadDescription(GetCurrentThread(), L"SharedMemoryShimDriver");

            
            vr::VREyeTrackingData_t data{};
            while (true) {
                // Wait for the next time to update.
                {
                    if (!m_active) {
                        break;
                    }
                }

                if (true) {
                    uint32_t seq1 = 0, seq2 = 0;
                    float x, y, z;

                    do {
                        seq1 = s->seq;
                        if (seq1 & 1)
                            continue; // writer in progress

                        x = s->x;
                        y = s->y;
                        z = s->z;

                        seq2 = s->seq;
                    } while (seq1 != seq2);

                    DirectX::XMStoreFloat3(
                        (DirectX::XMFLOAT3*)&data.vGazeTarget,
                        DirectX::XMVector3Normalize(DirectX::XMVectorSet(
                            x, y, z, 1
                        )
                    ));

                    data.bValid = data.bTracked = data.bActive = true;

                    data.bValid = data.bTracked = data.bActive = true;
                } else {
                    // Fallback to identity.
                    DirectX::XMStoreFloat3((DirectX::XMFLOAT3*)&data.vGazeTarget, DirectX::XMVectorSet(0, 0, -1, 1));
                    data.bValid = data.bTracked = data.bActive = false;
                }
                vr::VRDriverInput()->UpdateEyeTrackingComponent(m_eyeTrackingComponent, &data, 0.f);
            }

            DriverLog("Bye from SharedMemoryShimDriver::UpdateThread");

            TraceLoggingWriteStop(local, "SharedMemoryShimDriver");
        }

        void EnterStandby() override {
            m_shimmedDevice->EnterStandby();
        }

        void* GetComponent(const char* pchComponentNameAndVersion) override {
            return m_shimmedDevice->GetComponent(pchComponentNameAndVersion);
        }

        vr::DriverPose_t GetPose() override {
            return m_shimmedDevice->GetPose();
        }

        void DebugRequest(const char* pchRequest, char* pchResponseBuffer, uint32_t unResponseBufferSize) override {
            m_shimmedDevice->DebugRequest(pchRequest, pchResponseBuffer, unResponseBufferSize);
        }

        vr::ITrackedDeviceServerDriver* const m_shimmedDevice;
        std::thread m_listeningThread;

        vr::TrackedDeviceIndex_t m_deviceIndex = vr::k_unTrackedDeviceIndexInvalid;

        std::atomic<bool> m_active = false;
        std::thread m_updateThread;

        SharedState* s = map_shared_memory();

        vr::VRInputComponentHandle_t m_eyeTrackingComponent = 0;
    };
} // namespace driver_shim

namespace driver_shim {

    vr::ITrackedDeviceServerDriver* CreateSharedMemoryShim(vr::ITrackedDeviceServerDriver* shimmedDriver) {
        try {
            return new SharedMemoryShimDriver(shimmedDriver);
        } catch (EyeTrackerNotSupportedException&) {
            return shimmedDriver;
        }
    }

} // namespace driver_shim
