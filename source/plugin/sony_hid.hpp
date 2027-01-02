// Native PlayStation fallback for runners whose SDL/XInput paths do not provide live
// controller navigation. Runs on YASS's existing worker thread, never the game or
// render thread. A shared, read-only handle leaves the title's own input alone.
#pragma once
#define NOMINMAX
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <cstddef>
#include <vector>
#include <cwchar>
#include "sony_report.hpp"

namespace speedo::sony {
class Hid {
public:
    Hid() = default;
    Hid(const Hid&) = delete;
    Hid& operator=(const Hid&) = delete;
    ~Hid() { close(); }

    // Only while a menu is open. Windows libraries are system components, not
    // an additional dependency of the mod. Never write a report to the pad.
    bool read(State& out)
    {
        const ULONGLONG now = GetTickCount64();
        if (file_ == INVALID_HANDLE_VALUE) {
            if (now < next_probe_) return false;
            next_probe_ = now + 2000;
            wchar_t disabled[2]{};
            if (GetEnvironmentVariableW(L"VISE_HID_PAD", disabled, 2) == 1 && disabled[0] == L'0')
                return false;
            try { if (!open()) return false; }
            catch (...) { close(); return false; } // optional fallback, e.g. device enumeration allocation failure
        }
        // Drain a bounded number of immediately available reports to get the
        // current state. At most one asynchronous read remains pending.
        for (int i = 0; i != 16; ++i) {
            if (!pending_) {
                io_ = {};
                io_.hEvent = event_;
                ResetEvent(event_);
                if (!ReadFile(file_, report_.data(), static_cast<DWORD>(report_.size()), nullptr, &io_) &&
                    GetLastError() != ERROR_IO_PENDING) {
                    close(); return false;
                }
                pending_ = true;
            }
            DWORD bytes = 0;
            if (!GetOverlappedResult(file_, &io_, &bytes, FALSE)) {
                if (GetLastError() == ERROR_IO_INCOMPLETE) break;
                pending_ = false;
                close(); return false;
            }
            pending_ = false;
            if (bytes <= report_.size() && decode(product_, usb_, report_.data(), bytes, state_))
                updated_ = now;
        }
        if (!updated_ || now - updated_ > 500) return false;
        out = state_;
        return true;
    }

    void idle() noexcept { close(); next_probe_ = 0; }

    void close() noexcept
    {
        if (file_ != INVALID_HANDLE_VALUE) {
            if (pending_) {
                CancelIoEx(file_, &io_);
                DWORD bytes = 0;
                // The OS still owns the OVERLAPPED and buffer until completion.
                GetOverlappedResult(file_, &io_, &bytes, TRUE);
            }
            CloseHandle(file_);
            file_ = INVALID_HANDLE_VALUE;
        }
        if (event_) { CloseHandle(event_); event_ = nullptr; }
        pending_ = false;
        updated_ = 0;
        state_ = {};
    }

private:
    HANDLE file_ = INVALID_HANDLE_VALUE, event_ = nullptr;
    OVERLAPPED io_{};
    std::vector<uint8_t> report_;
    State state_{};
    uint16_t product_ = 0;
    bool usb_ = false, pending_ = false;
    ULONGLONG next_probe_ = 0, updated_ = 0;

    static bool is_sony_path(const wchar_t* path)
    {
        for (; *path; ++path) if (!_wcsnicmp(path, L"054c", 4)) return true;
        return false;
    }

    bool open()
    {
        GUID guid{};
        HidD_GetHidGuid(&guid);
        const HDEVINFO devices = SetupDiGetClassDevsW(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (devices == INVALID_HANDLE_VALUE) return false;
        struct Devices { HDEVINFO value; ~Devices() { SetupDiDestroyDeviceInfoList(value); } } guard{devices};
        SP_DEVICE_INTERFACE_DATA iface{};
        iface.cbSize = sizeof(iface);
        for (DWORD i = 0; SetupDiEnumDeviceInterfaces(devices, nullptr, &guid, i, &iface); ++i) {
            DWORD size = 0;
            SetupDiGetDeviceInterfaceDetailW(devices, &iface, nullptr, 0, &size, nullptr);
            if (size < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)) continue;
            std::vector<std::max_align_t> storage(size / sizeof(std::max_align_t) + 1);
            auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(storage.data());
            detail->cbSize = sizeof(*detail);
            if (!SetupDiGetDeviceInterfaceDetailW(devices, &iface, detail, size, nullptr, nullptr) ||
                !is_sony_path(detail->DevicePath)) continue;
            HANDLE file = CreateFileW(detail->DevicePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                     nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
            if (file == INVALID_HANDLE_VALUE) continue;
            struct File { HANDLE value; ~File() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); } } candidate{file};
            HIDD_ATTRIBUTES attr{};
            attr.Size = sizeof(attr);
            if (!HidD_GetAttributes(file, &attr) || !supported(attr.VendorID, attr.ProductID)) continue;
            PHIDP_PREPARSED_DATA prep = nullptr;
            if (!HidD_GetPreparsedData(file, &prep)) continue;
            HIDP_CAPS caps{};
            const bool known = HidP_GetCaps(prep, &caps) == HIDP_STATUS_SUCCESS;
            HidD_FreePreparsedData(prep);
            if (!known || caps.UsagePage != 1 || caps.Usage != 5 || caps.InputReportByteLength < 10) continue;
            report_.resize(caps.InputReportByteLength);
            event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (!event_) return false;
            file_ = file;
            candidate.value = INVALID_HANDLE_VALUE;
            product_ = attr.ProductID;
            usb_ = caps.InputReportByteLength <= 64;
            return true;
        }
        return false;
    }
};
} // namespace speedo::sony
