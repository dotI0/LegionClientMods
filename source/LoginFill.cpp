#define WIN32_LEAN_AND_MEAN
#include "LoginFill.h"
#include "ClientProfile.h"
#include "RememberedLogin.h"
#include <cstring>

namespace
{
    struct LuaProfile
    {
        unsigned Build;
        WowLogin::Signature LoadBuffer;
        WowLogin::Signature PushString;
        WowLogin::Signature ProtectedCall;
        WowLogin::Signature SetTop;
        WowLogin::Signature GetField;
        WowLogin::Signature ToNumber;
    };

    constexpr LuaProfile LuaProfiles[] =
    {
        {
            26972,
            { 0x2C2F90, "\x48\x83\xEC\x38\x49\x83\xF8\x03\x72\x19\x80\x3A\xEF\x75\x14" },
            { 0x2C0420, "\x48\x85\xD2\x75\x1C\x48\x8B\x51\x18\x48\x8B\x05\x90\x61\x61\x01" },
            { 0x2C00B0, "\x48\x89\x5C\x24\x08\x57\x48\x83\xEC\x40\x41\x8B\xF8\x44\x8B\xD2\x48\x8B\xD9" },
            { 0x2C0DA0, "\x85\xD2\x78\x53\x48\x63\xC2\x48\x8D\x14\x40\x4C\x8D\x04\xD5\x00\x00\x00\x00" },
            { 0x2BF9E0, "\x48\x89\x5C\x24\x08\x57\x48\x83\xEC\x40\x4D\x8B\xD0\x48\x8B\xD9\xE8\xAB\xF6\xFF\xFF" },
            { 0x2C10E0, "\x48\x83\xEC\x48\xE8\xB7\xDF\xFF\xFF\x83\x78\x08\x03\x74\x1A\x48\x8D\x54\x24\x20" }
        },
        {
            26365,
            { 0x2B3A00, "\x48\x83\xEC\x38\x49\x83\xF8\x03\x72\x19\x80\x3A\xEF\x75\x14" },
            { 0x2B0E90, "\x48\x85\xD2\x75\x1C\x48\x8B\x51\x18\x48\x8B\x05\x20\xD7\x61\x01" },
            { 0x2B0B20, "\x48\x89\x5C\x24\x08\x57\x48\x83\xEC\x40\x41\x8B\xF8\x44\x8B\xD2\x48\x8B\xD9" },
            { 0x2B1810, "\x85\xD2\x78\x53\x48\x63\xC2\x48\x8D\x14\x40\x4C\x8D\x04\xD5\x00\x00\x00\x00" },
            { 0x2B0450, "\x48\x89\x5C\x24\x08\x57\x48\x83\xEC\x40\x4D\x8B\xD0\x48\x8B\xD9\xE8\xAB\xF6\xFF\xFF" },
            { 0x2B1B50, "\x48\x83\xEC\x48\xE8\xB7\xDF\xFF\xFF\x83\x78\x08\x03\x74\x1A\x48\x8D\x54\x24\x20" }
        }
    };

    constexpr int LuaGlobalsIndex = -10002;
    constexpr char LoginScreenSerial[] = "LegionClientModsLoginScreenSerial";
    constexpr char WatchScript[] =
        "local key = ... "
        "local ui = AccountLogin and AccountLogin.UI "
        "local edit = ui and ui.PasswordEditBox "
        "if type(_G[key]) == 'number' or not edit or not edit:HasScript('OnShow') then return end "
        "edit:HookScript('OnShow', function() _G[key] = _G[key] + 1 end) "
        "_G[key] = edit:IsVisible() and 2 or 1";

    constexpr char FillScript[] =
        "local portal, account, password = ... "
        "local frame = AccountLogin "
        "if not frame or not frame:IsVisible() then return end "
        "local ui = frame.UI "
        "local user = ui and ui.AccountEditBox "
        "local edit = ui and ui.PasswordEditBox "
        "if not user or not user:IsVisible() or not edit or not edit:IsVisible() then return end "
        "if string.lower(GetCVar('portal') or '') ~= portal then return end "
        "local current = user:GetText() or '' "
        "if (current ~= '' and string.lower(current) ~= string.lower(account)) "
        "or edit:GetNumLetters() ~= 0 then return end "
        "if current == '' then user:SetText(account) end "
        "edit:SetText(password)";

    using LoadBuffer = int (*)(void*, char const*, std::size_t, char const*);
    using PushString = void (*)(void*, char const*);
    using ProtectedCall = int (*)(void*, int, int, int);
    using SetTop = void (*)(void*, int);
    using GetField = void (*)(void*, int, char const*);
    using ToNumber = double (*)(void*, int);

    std::uintptr_t Image = 0;
    LuaProfile const* ActiveProfile = nullptr;
    bool LoginWatchStarted = false;
    double LastLoginScreen = 1;

    bool Matches(std::uintptr_t image, WowLogin::Signature const& signature)
    {
        char bytes[32]{};
        SIZE_T read = 0;
        return signature.Bytes.size() <= sizeof(bytes) && ReadProcessMemory(GetCurrentProcess(),
            reinterpret_cast<void const*>(image + signature.Rva), bytes, signature.Bytes.size(), &read) &&
            read == signature.Bytes.size() && std::memcmp(bytes, signature.Bytes.data(), read) == 0;
    }

    void WatchLoginScreen(void* lua)
    {
        auto const load = reinterpret_cast<LoadBuffer>(Image + ActiveProfile->LoadBuffer.Rva);
        auto const pop = reinterpret_cast<SetTop>(Image + ActiveProfile->SetTop.Rva);
        if (load(lua, WatchScript, sizeof(WatchScript) - 1, "LegionClientMods.LoginWatch") != 0)
        {
            pop(lua, -2);
            return;
        }
        auto const push = reinterpret_cast<PushString>(Image + ActiveProfile->PushString.Rva);
        auto const call = reinterpret_cast<ProtectedCall>(Image + ActiveProfile->ProtectedCall.Rva);
        push(lua, LoginScreenSerial);
        if (call(lua, 1, 0, 0) != 0)
            pop(lua, -2);
    }

    template<std::size_t Size>
    bool ToUtf8(wchar_t const* input, char (&output)[Size])
    {
        return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, input, -1, output,
            static_cast<int>(Size), nullptr, nullptr) > 0;
    }
}

bool WowLogin::PrepareLoginFill(std::uintptr_t image, unsigned build)
{
    for (LuaProfile const& profile : LuaProfiles)
        if (profile.Build == build && Matches(image, profile.LoadBuffer) && Matches(image, profile.PushString) &&
            Matches(image, profile.ProtectedCall) && Matches(image, profile.SetTop) &&
            Matches(image, profile.GetField) && Matches(image, profile.ToNumber))
        {
            Image = image;
            ActiveProfile = &profile;
            return true;
        }
    return false;
}

void WowLogin::ResetLoginScreenWatch()
{
    LoginWatchStarted = false;
    LastLoginScreen = 1;
}

void WowLogin::FillRememberedLogin(std::uintptr_t state)
{
    if (!ActiveProfile)
        return;
    auto* const lua = reinterpret_cast<void*>(state);
    if (!LoginWatchStarted)
    {
        LoginWatchStarted = true;
        WatchLoginScreen(lua);
    }

    // Only the non-secret OnShow counter is read during regular checks.
    auto const get = reinterpret_cast<GetField>(Image + ActiveProfile->GetField.Rva);
    auto const number = reinterpret_cast<ToNumber>(Image + ActiveProfile->ToNumber.Rva);
    auto const setTop = reinterpret_cast<SetTop>(Image + ActiveProfile->SetTop.Rva);
    get(lua, LuaGlobalsIndex, LoginScreenSerial);
    double const shown = number(lua, -1);
    setTop(lua, -2);
    if (!(shown > LastLoginScreen))
        return;
    LastLoginScreen = shown;

    wchar_t imagePath[MAX_PATH]{};
    DWORD const length = GetModuleFileNameW(nullptr, imagePath, _countof(imagePath));
    if (!length || length >= _countof(imagePath))
        return;
    std::wstring const path(imagePath);
    std::size_t const separator = path.find_last_of(L"\\/");
    if (separator == std::wstring::npos)
        return;

    RememberedLogin login;
    if (ReadRememberedLogin(path.substr(0, separator + 1), login))
        return;

    char portal[sizeof(login.Portal) * 2]{};
    char account[sizeof(login.Account) * 2]{};
    char password[sizeof(login.Password) * 2]{};
    if (ToUtf8(login.Portal, portal) && ToUtf8(login.Account, account) && ToUtf8(login.Password, password))
    {
        auto const load = reinterpret_cast<LoadBuffer>(Image + ActiveProfile->LoadBuffer.Rva);
        if (load(lua, FillScript, sizeof(FillScript) - 1, "LegionClientMods.LoginFill") != 0)
            setTop(lua, -2);
        else
        {
            auto const push = reinterpret_cast<PushString>(Image + ActiveProfile->PushString.Rva);
            auto const call = reinterpret_cast<ProtectedCall>(Image + ActiveProfile->ProtectedCall.Rva);
            push(lua, portal);
            push(lua, account);
            push(lua, password);
            SecureZeroMemory(password, sizeof(password));
            SecureZeroMemory(login.Password, sizeof(login.Password));
            if (call(lua, 3, 0, 0) != 0)
                setTop(lua, -2);
        }
    }
    SecureZeroMemory(password, sizeof(password));
}
