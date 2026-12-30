#include "Releases.h"

#include <windows.h>
#include <winhttp.h>

#include <array>
#include <fstream>
#include <memory>
#include <stdexcept>

namespace Ace::Hub
{
    namespace
    {
        constexpr wchar_t Repository[] = L"/datanetgroup/AceEngine/releases";
        constexpr wchar_t Headers[] = L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2026-03-10\r\n";
        constexpr DWORD StatusCode = WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER;

        using Internet = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;

        void Check(BOOL ok)
        {
            if (ok)
                return;
            const auto code = GetLastError();
            if (code == ERROR_WINHTTP_TIMEOUT)
                throw std::runtime_error("GitHub timed out. Check your connection and retry.");
            if (code == ERROR_WINHTTP_SECURE_FAILURE)
                throw std::runtime_error("Windows could not verify the secure connection to GitHub.");
            throw std::runtime_error("Cannot reach GitHub. Check your connection and retry (WinHTTP "
                + std::to_string(code) + ").");
        }

        Internet Own(HINTERNET handle)
        {
            Check(handle != nullptr);
            return {handle, WinHttpCloseHandle};
        }

        Internet Session()
        {
            auto session = Own(WinHttpOpen(L"AceHub/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
            Check(WinHttpSetTimeouts(session.get(), 6000, 8000, 10000, 15000));
            return session;
        }

        std::wstring Header(HINTERNET request, DWORD key, const wchar_t* name = nullptr)
        {
            DWORD bytes{};
            if (!WinHttpQueryHeaders(request, key, name, nullptr, &bytes, nullptr)
                && GetLastError() == ERROR_WINHTTP_HEADER_NOT_FOUND)
                return {};
            if (!bytes || bytes > 64 * 1024)
                throw std::runtime_error("Unexpected header from GitHub.");
            std::wstring value(bytes / sizeof(wchar_t), L'\0');
            Check(WinHttpQueryHeaders(request, key, name, value.data(), &bytes, nullptr));
            value.resize(bytes / sizeof(wchar_t));
            return value;
        }

        // Do not accept a URL supplied by a release author. The download starts
        // at the fixed repository and can only redirect to GitHub's HTTPS CDN.
        void Redirect(const std::wstring& url, std::wstring& host, std::wstring& path)
        {
            const auto slash = url.find(L'/', 8);
            if (!url.starts_with(L"https://") || slash == url.npos || url.find_first_of(L"\r\n\\# ") != url.npos)
                throw std::runtime_error("Invalid release redirect from GitHub.");
            host = url.substr(8, slash - 8);
            if (host != L"release-assets.githubusercontent.com" && host != L"objects.githubusercontent.com"
                && host != L"github-releases.githubusercontent.com")
                throw std::runtime_error("Unexpected release download host. Check the GitHub release.");
            path = url.substr(slash);
        }

        template<typename Write>
        bool Get(HINTERNET session, bool asset, std::wstring path, std::uint32_t limit, Transfer& transfer, Write write)
        {
            std::wstring host = asset ? L"github.com" : L"api.github.com";
            for (int attempt = 0; attempt < 4; ++attempt)
            {
                transfer.Check();
                const auto connection = Own(WinHttpConnect(session, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0));
                const auto request = Own(WinHttpOpenRequest(connection.get(), L"GET", path.c_str(), nullptr,
                    WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE | WINHTTP_FLAG_ESCAPE_DISABLE));
                const auto handle = request.get();
                DWORD flags = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS;
                Check(WinHttpSetOption(handle, WINHTTP_OPTION_DISABLE_FEATURE, &flags, sizeof(flags)));
                DWORD policy = WINHTTP_AUTOLOGON_SECURITY_LEVEL_HIGH;
                Check(WinHttpSetOption(handle, WINHTTP_OPTION_AUTOLOGON_POLICY, &policy, sizeof(policy)));
                Check(WinHttpSendRequest(handle, asset ? WINHTTP_NO_ADDITIONAL_HEADERS : Headers, asset ? 0 : -1L,
                    WINHTTP_NO_REQUEST_DATA, 0, 0, 0));
                Check(WinHttpReceiveResponse(handle, nullptr));
                DWORD status{}, size = sizeof(status);
                Check(WinHttpQueryHeaders(handle, StatusCode, nullptr, &status, &size, nullptr));
                if (asset && (status == 301 || status == 302 || status == 303 || status == 307 || status == 308))
                {
                    Redirect(Header(handle, WINHTTP_QUERY_LOCATION), host, path);
                    continue;
                }
                if (status == 403 || status == 429)
                    throw std::runtime_error("GitHub refused the request or reached its rate limit. Retry later.");
                if (status == 404 && asset)
                    throw std::runtime_error("This SDK is no longer available. Refresh the release list.");
                if (status != 200)
                    throw std::runtime_error("GitHub returned HTTP " + std::to_string(status) + ". Retry later.");

                std::array<char, 65536> buffer;
                std::uint32_t count{};
                for (;;)
                {
                    transfer.Check();
                    DWORD read{};
                    Check(WinHttpReadData(handle, buffer.data(), static_cast<DWORD>(buffer.size()), &read));
                    if (!read)
                        break;
                    if (read > limit - count)
                        throw std::runtime_error("The GitHub response exceeded the expected size.");
                    write(buffer.data(), read);
                    count += read;
                    if (asset)
                        transfer.received = count;
                }
                return !asset && Header(handle, WINHTTP_QUERY_CUSTOM, L"Link").find(L"rel=\"next\"") != std::wstring::npos;
            }
            throw std::runtime_error("Too many redirects for the GitHub release.");
        }
    }

    Releases ListReleases(Transfer& transfer)
    {
        const auto session = Session();
        Releases releases;
        for (int page = 1; page <= 20; ++page)
        {
            std::string json;
            const auto path = std::wstring(L"/repos") + Repository + L"?per_page=100&page=" + std::to_wstring(page);
            const bool more = Get(session.get(), false, path, 8 * 1024 * 1024, transfer,
                [&](const char* data, DWORD size) { json.append(data, size); });
            try { AppendReleases(releases, json); }
            catch (const std::invalid_argument&) { throw std::runtime_error("Invalid release list from GitHub."); }
            if (!more)
                return releases;
        }
        throw std::runtime_error("Too many pages in the GitHub release list.");
    }

    void DownloadRelease(const Release& release, const fs::path& output, Transfer& transfer)
    {
        const auto session = Session();
        std::ofstream file(output, std::ios::binary);
        const auto path = std::wstring(Repository) + L"/download/" + Display(release.tag) + L"/" + Display(release.FileName());
        Get(session.get(), true, path, release.bytes, transfer, [&](const char* data, DWORD size) {
            if (!file.write(data, size))
                throw std::runtime_error("Cannot write the SDK ZIP. Check available disk space.");
        });
        file.close();
        if (!file)
            throw std::runtime_error("Could not save the SDK ZIP.");
    }
}
