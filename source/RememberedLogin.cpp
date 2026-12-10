#define WIN32_LEAN_AND_MEAN
#include "RememberedLogin.h"
#include <dpapi.h>
#include <cwchar>
#include <cstring>
#include <string_view>

namespace
{
    constexpr DWORD MaxProtectedSize = 32768;
    constexpr DWORD MaxConfigSize = 1048576;

    DWORD ReadFileContents(std::wstring const& file, DWORD limit, std::string& data)
    {
        HANDLE const handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
            OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (handle == INVALID_HANDLE_VALUE)
            return GetLastError();

        BY_HANDLE_FILE_INFORMATION info{};
        DWORD error = ERROR_SUCCESS;
        if (!GetFileInformationByHandle(handle, &info))
            error = GetLastError();
        else if ((info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
            info.nFileSizeHigh || !info.nFileSizeLow || info.nFileSizeLow > limit)
            error = ERROR_INVALID_DATA;
        else
        {
            data.resize(info.nFileSizeLow);
            DWORD count = 0;
            if (!ReadFile(handle, data.data(), info.nFileSizeLow, &count, nullptr))
                error = GetLastError();
            else if (count != info.nFileSizeLow)
                error = ERROR_HANDLE_EOF;
        }
        CloseHandle(handle);
        return error;
    }

    bool IsPortalCharacter(char ch)
    {
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
            ch == '.' || ch == '-' || ch == ':' || ch == '[' || ch == ']';
    }

    DWORD ReadPortal(std::wstring const& configPath, wchar_t (&portal)[256])
    {
        std::string config;
        if (DWORD const error = ReadFileContents(configPath, MaxConfigSize, config))
            return error;

        char const prefix[] = "SET portal \"";
        std::size_t start = config.compare(0, 3, "\xef\xbb\xbf") == 0 ? 3 : 0;
        while (start < config.size())
        {
            std::size_t const lineEnd = config.find_first_of("\r\n", start);
            if (_strnicmp(config.c_str() + start, prefix, sizeof(prefix) - 1) == 0)
            {
                std::size_t const value = start + sizeof(prefix) - 1;
                std::size_t const quote = config.find('"', value);
                if (quote == std::string::npos || quote > lineEnd || quote == value || quote - value >= _countof(portal))
                    return ERROR_INVALID_DATA;
                for (std::size_t i = 0; i < quote - value; ++i)
                {
                    char const ch = config[value + i];
                    if (!IsPortalCharacter(ch))
                        return ERROR_INVALID_DATA;
                    portal[i] = ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch;
                }
                portal[quote - value] = 0;
                return ERROR_SUCCESS;
            }
            if (lineEnd == std::string::npos)
                break;
            start = config.find_first_not_of("\r\n", lineEnd);
        }
        return ERROR_NOT_FOUND;
    }

    bool IsWtfFileName(wchar_t const* name)
    {
        std::wstring_view const file(name);
        return file.size() > 4 && file.find_first_of(L"\\/:*?\"<>|") == std::wstring_view::npos &&
            _wcsicmp(name + file.size() - 4, L".wtf") == 0;
    }

    DWORD ReadAlternatePortal(std::wstring const& wtfDirectory, wchar_t (&portal)[256])
    {
        WIN32_FIND_DATAW entry{};
        HANDLE const search = FindFirstFileW((wtfDirectory + L"*.wtf").c_str(), &entry);
        if (search == INVALID_HANDLE_VALUE)
            return GetLastError();

        wchar_t candidate[MAX_PATH]{};
        DWORD error = ERROR_SUCCESS;
        do
        {
            if ((entry.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
                !IsWtfFileName(entry.cFileName))
                continue;
            if (candidate[0])
            {
                error = ERROR_DUP_NAME;
                break;
            }
            wcscpy_s(candidate, entry.cFileName);
        } while (FindNextFileW(search, &entry));

        DWORD const findError = GetLastError();
        FindClose(search);
        if (error)
            return error;
        if (findError != ERROR_NO_MORE_FILES)
            return findError;
        if (!candidate[0])
            return ERROR_FILE_NOT_FOUND;
        return ReadPortal(wtfDirectory + candidate, portal);
    }

    DWORD ReadClientPortal(std::wstring const& directory, std::vector<wchar_t const*> const& clientArguments,
        wchar_t (&portal)[256])
    {
        wchar_t const* configName = nullptr;
        for (std::size_t i = 0; i < clientArguments.size(); ++i)
        {
            if (_wcsicmp(clientArguments[i], L"-config") != 0)
                continue;
            if (++i == clientArguments.size() || !IsWtfFileName(clientArguments[i]))
                return ERROR_INVALID_NAME;
            if (configName && _wcsicmp(configName, clientArguments[i]) != 0)
                return ERROR_DUP_NAME;
            configName = clientArguments[i];
        }

        std::wstring const wtfDirectory = directory + L"WTF\\";
        if (configName)
            return ReadPortal(wtfDirectory + configName, portal);
        DWORD const error = ReadPortal(wtfDirectory + L"Config.wtf", portal);
        return error == ERROR_FILE_NOT_FOUND ? ReadAlternatePortal(wtfDirectory, portal) : error;
    }

    DWORD SaveLogin(std::wstring const& directory, WowLogin::RememberedLogin const& login)
    {
        auto* const fields = const_cast<WowLogin::LoginFields*>(static_cast<WowLogin::LoginFields const*>(&login));
        DATA_BLOB input{ sizeof(*fields), reinterpret_cast<BYTE*>(fields) };
        DATA_BLOB output{};
        if (!CryptProtectData(&input, L"LegionClientMods login", nullptr, nullptr, nullptr,
            CRYPTPROTECT_UI_FORBIDDEN, &output))
            return GetLastError();

        wchar_t temporary[MAX_PATH]{};
        DWORD error = ERROR_SUCCESS;
        if (!GetTempFileNameW(directory.c_str(), L"LCM", 0, temporary))
            error = GetLastError();
        else
        {
            HANDLE const file = CreateFileW(temporary, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
            if (file == INVALID_HANDLE_VALUE)
                error = GetLastError();
            else
            {
                DWORD written = 0;
                if (!WriteFile(file, output.pbData, output.cbData, &written, nullptr))
                    error = GetLastError();
                else if (written != output.cbData)
                    error = ERROR_WRITE_FAULT;
                else if (!FlushFileBuffers(file))
                    error = GetLastError();
                CloseHandle(file);
            }
            if (!error && !MoveFileExW(temporary, (directory + WowLogin::LoginFileName).c_str(),
                MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                error = GetLastError();
            if (error)
                DeleteFileW(temporary);
        }

        LocalFree(output.pbData);
        return error;
    }

    template<std::size_t Size>
    bool ValidText(wchar_t const (&text)[Size])
    {
        return *text && std::wmemchr(text, 0, Size);
    }
}

DWORD WowLogin::ReadRememberedLogin(std::wstring const& directory, RememberedLogin& login)
{
    std::string encrypted;
    if (DWORD const error = ReadFileContents(directory + LoginFileName, MaxProtectedSize, encrypted))
        return error;

    DATA_BLOB input{ static_cast<DWORD>(encrypted.size()), reinterpret_cast<BYTE*>(encrypted.data()) };
    DATA_BLOB output{};
    if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output))
        return GetLastError();

    auto* const fields = static_cast<LoginFields*>(&login);
    bool valid = output.cbData == sizeof(*fields);
    if (valid)
    {
        std::memcpy(fields, output.pbData, sizeof(*fields));
        valid = login.Version == 1 && ValidText(login.Portal) && ValidText(login.Account) && ValidText(login.Password);
    }
    SecureZeroMemory(output.pbData, output.cbData);
    LocalFree(output.pbData);
    if (!valid)
    {
        SecureZeroMemory(fields, sizeof(*fields));
        return ERROR_INVALID_DATA;
    }
    return ERROR_SUCCESS;
}

DWORD WowLogin::PrepareRememberedLogin(std::wstring const& directory, std::vector<wchar_t const*> const& clientArguments)
{
    RememberedLogin login;
    if (DWORD const error = ReadClientPortal(directory, clientArguments, login.Portal))
        return error;
    {
        RememberedLogin saved;
        if (ReadRememberedLogin(directory, saved) == ERROR_SUCCESS && std::wcscmp(saved.Portal, login.Portal) == 0)
            return ERROR_SUCCESS;
    }

    std::wstring const prompt = L"Store a WoW login for " + std::wstring(login.Portal) +
        L" in an encrypted file next to the client.";
    CREDUI_INFOW ui{};
    ui.cbSize = sizeof(ui);
    ui.pszCaptionText = L"LegionClientMods - Remember password";
    ui.pszMessageText = prompt.c_str();
    BOOL save = FALSE;
    DWORD const result = CredUIPromptForCredentialsW(&ui, login.Portal, nullptr, 0, login.Account, _countof(login.Account),
        login.Password, _countof(login.Password), &save,
        CREDUI_FLAGS_GENERIC_CREDENTIALS | CREDUI_FLAGS_ALWAYS_SHOW_UI | CREDUI_FLAGS_DO_NOT_PERSIST |
        CREDUI_FLAGS_EXCLUDE_CERTIFICATES);
    if (result != ERROR_SUCCESS)
        return result;
    if (!ValidText(login.Account) || !ValidText(login.Password))
        return ERROR_INVALID_DATA;
    return SaveLogin(directory, login);
}

DWORD WowLogin::ForgetRememberedLogin(std::wstring const& directory)
{
    if (DeleteFileW((directory + LoginFileName).c_str()))
        return ERROR_SUCCESS;
    DWORD const error = GetLastError();
    return error == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : error;
}
