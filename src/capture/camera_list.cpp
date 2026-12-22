#include "capture/camera_list.hpp"

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>

#include <mfapi.h>
#include <mfidl.h>

#pragma comment(lib, "mf.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "ole32.lib")
#endif

namespace cg {

#ifdef _WIN32
namespace {

std::string to_utf8(const wchar_t* text, int length) {
    if (length <= 0) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, length, nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, length, out.data(), size, nullptr, nullptr);
    return out;
}

}  // namespace

std::vector<std::string> list_cameras() {
    std::vector<std::string> names;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(MFStartup(MF_VERSION))) {
        IMFAttributes* attributes = nullptr;
        IMFActivate** devices = nullptr;
        UINT32 count = 0;
        if (SUCCEEDED(MFCreateAttributes(&attributes, 1)) &&
            SUCCEEDED(attributes->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                                          MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID)) &&
            SUCCEEDED(MFEnumDeviceSources(attributes, &devices, &count))) {
            for (UINT32 i = 0; i < count; ++i) {
                wchar_t* text = nullptr;
                UINT32 length = 0;
                // 名前を読めないカメラも、番号がずれないように、空の名前で入れておく
                if (SUCCEEDED(devices[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &text, &length))) {
                    names.push_back(to_utf8(text, static_cast<int>(length)));
                    CoTaskMemFree(text);
                } else {
                    names.emplace_back();
                }
                devices[i]->Release();
            }
            CoTaskMemFree(devices);
        }
        if (attributes != nullptr) attributes->Release();
        MFShutdown();
    }
    if (SUCCEEDED(com)) CoUninitialize();
    return names;
}
#else
std::vector<std::string> list_cameras() { return {}; }
#endif

}  // namespace cg
