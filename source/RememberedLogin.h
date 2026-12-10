#pragma once

#include <windows.h>
#include <wincred.h>
#include <string>
#include <vector>

namespace WowLogin
{
    inline constexpr wchar_t LoginFileName[] = L"LegionClientMods.login";

    struct LoginFields
    {
        DWORD Version = 1;
        wchar_t Portal[256]{};
        wchar_t Account[CREDUI_MAX_USERNAME_LENGTH + 1]{};
        wchar_t Password[CREDUI_MAX_PASSWORD_LENGTH + 1]{};
    };

    struct RememberedLogin : LoginFields
    {
        RememberedLogin() = default;
        RememberedLogin(RememberedLogin const&) = delete;
        RememberedLogin& operator=(RememberedLogin const&) = delete;
        ~RememberedLogin() { SecureZeroMemory(static_cast<LoginFields*>(this), sizeof(LoginFields)); }
    };

    DWORD ReadRememberedLogin(std::wstring const& directory, RememberedLogin& login);
    DWORD PrepareRememberedLogin(std::wstring const& directory, std::vector<wchar_t const*> const& clientArguments);
    DWORD ForgetRememberedLogin(std::wstring const& directory);
}
