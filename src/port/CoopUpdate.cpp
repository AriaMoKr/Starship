// @coop: in-game update check for Starship: Co-op Unleashed.
//
// When the game starts (unless turned off in the Co-op menu), a background thread asks the GitHub API for the
// repository's releases. If one is newer than COOP_VERSION, a pop-up offers to update:
//   Yes    - Windows: downloads the release's *Setup.exe, checks it against the checksum GitHub lists for it, starts it
//            with /UPDATE, and closes the game; the installer waits for the game to exit, updates it in place
//            (settings, saves and the extracted game data are kept), and starts it again. Steam Deck / Linux (Proton),
//            or a release without a Setup.exe (this fork's have none) or without its checksum: opens the release page
//            instead.
//   No     - asks again next time.
//   Cancel - skips that version (asks again when a newer one comes out).
// Nothing is shown when there's no update or GitHub can't be reached (or the repository is still private).

#include "CoopUpdate.h"
#include "coop_version.h"

#include <spdlog/spdlog.h>

#ifdef _WIN32
#include <libultraship/libultraship.h>
#include <nlohmann/json.hpp>

#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>
#include <shellapi.h>

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "winhttp.lib")

namespace {

std::atomic<bool> sChecking{ false };

std::wstring Widen(const std::string& s) {
    if (s.empty()) {
        return L"";
    }
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

// GET an https URL; follows redirects (GitHub's downloads redirect to its file servers). Returns the HTTP status, or
// -1 if there was no answer, -2 if the file couldn't be written, -3 if the connection broke off partway.
int HttpGet(const std::wstring& url, std::string* body, const std::wstring& saveTo = L"") {
    URL_COMPONENTS uc = { sizeof(uc) };
    wchar_t host[256] = {};
    wchar_t path[2048] = {};
    uc.lpszHostName = host;
    uc.dwHostNameLength = ARRAYSIZE(host);
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = ARRAYSIZE(path);
    wchar_t extra[1024] = {};
    uc.lpszExtraInfo = extra;
    uc.dwExtraInfoLength = ARRAYSIZE(extra);
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) {
        return -1;
    }
    std::wstring fullPath = std::wstring(path) + extra;

    int status = -1;
    HINTERNET session = WinHttpOpen(L"StarshipCoopUnleashed-Updater/" COOP_VERSION, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == nullptr) { // older Windows / Wine without automatic proxy support
        session = WinHttpOpen(L"StarshipCoopUnleashed-Updater/" COOP_VERSION, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    }
    HINTERNET conn = session ? WinHttpConnect(session, host, uc.nPort, 0) : nullptr;
    HINTERNET req = conn ? WinHttpOpenRequest(conn, L"GET", fullPath.c_str(), nullptr, WINHTTP_NO_REFERER,
                                              WINHTTP_DEFAULT_ACCEPT_TYPES,
                                              (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0)
                         : nullptr;
    if (req != nullptr) {
        WinHttpSetTimeouts(req, 8000, 8000, 15000, 60000);
        const wchar_t* headers = L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\n";
        if (WinHttpSendRequest(req, saveTo.empty() ? headers : WINHTTP_NO_ADDITIONAL_HEADERS,
                               saveTo.empty() ? (DWORD)-1L : 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(req, nullptr)) {
            DWORD code = 0;
            DWORD len = sizeof(code);
            WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                                &code, &len, WINHTTP_NO_HEADER_INDEX);
            status = (int)code;

            FILE* out = nullptr;
            if (!saveTo.empty() && status == 200) {
                out = _wfopen(saveTo.c_str(), L"wb");
                if (out == nullptr) {
                    status = -2;
                }
            }
            if (status == 200) {
                std::vector<char> buf(64 * 1024);
                DWORD got = 0;
                do {
                    if (!WinHttpReadData(req, buf.data(), (DWORD)buf.size(), &got)) {
                        status = -3;
                    } else if (out != nullptr && fwrite(buf.data(), 1, got, out) != got) {
                        status = -2;
                    } else if (body != nullptr) {
                        body->append(buf.data(), got);
                    }
                } while (status == 200 && got > 0);
            }
            if (out != nullptr && fclose(out) != 0 && status == 200) {
                status = -2;
            }
        }
    }
    if (req) {
        WinHttpCloseHandle(req);
    }
    if (conn) {
        WinHttpCloseHandle(conn);
    }
    if (session) {
        WinHttpCloseHandle(session);
    }
    return status;
}

// A file's checksum the way GitHub writes it: "sha256:" and 64 hex digits
std::string FileChecksum(const std::wstring& path) {
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
    std::string data{ std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
    UCHAR hash[32] = {};
    BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (PUCHAR)data.data(), (ULONG)data.size(), hash, sizeof(hash));
    std::string checksum = "sha256:";
    for (UCHAR byte : hash) {
        char hex[3];
        snprintf(hex, sizeof(hex), "%02x", byte);
        checksum += hex;
    }
    return checksum;
}

// A text field of GitHub's answer, or "" if it's missing or null (the title is null when a release has none)
std::string TextField(const nlohmann::json& object, const char* key) {
    auto field = object.find(key);
    return (field != object.end() && field->is_string()) ? field->get<std::string>() : "";
}

// "v1.2.3" / "1.2.3-beta" -> {1,2,3}
std::vector<int> ParseVersion(std::string s) {
    std::vector<int> v;
    size_t i = 0;
    while (i < s.size() && !isdigit((unsigned char)s[i])) {
        i++;
    }
    while (i < s.size() && v.size() < 4) {
        if (!isdigit((unsigned char)s[i])) {
            break;
        }
        int n = 0;
        while (i < s.size() && isdigit((unsigned char)s[i])) {
            n = n * 10 + (s[i] - '0');
            i++;
        }
        v.push_back(n);
        if (i < s.size() && s[i] == '.') {
            i++;
        } else {
            break;
        }
    }
    while (v.size() < 3) {
        v.push_back(0);
    }
    return v;
}

bool RunningUnderWine() {
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    return ntdll != nullptr && GetProcAddress(ntdll, "wine_get_version") != nullptr;
}

void Notice(const std::wstring& text, UINT icon) {
    MessageBoxW(nullptr, text.c_str(), L"" COOP_PRODUCT_NAME, MB_OK | icon | MB_TOPMOST | MB_SETFOREGROUND);
}

void CheckForUpdate(bool manual) {
    // STARSHIP_COOP_UPDATE_REPO=owner/name points the check at another repository (for testing)
    const char* repoOverride = getenv("STARSHIP_COOP_UPDATE_REPO");
    std::wstring repo = (repoOverride != nullptr) ? Widen(repoOverride) : std::wstring(L"" COOP_GITHUB_REPO);
    std::string body;
    int status = HttpGet(L"https://api.github.com/repos/" + repo + L"/releases?per_page=20", &body);
    if (status != 200) {
        SPDLOG_INFO("Update check: GitHub answered {} (no network, or the repository is private)", status);
        if (manual) {
            Notice(L"Couldn't check for updates (GitHub answered " + std::to_wstring(status) +
                       L").\n\nCheck your internet connection. If the project's GitHub page is still private, the "
                       L"update check starts working once it's public.",
                   MB_ICONWARNING);
        }
        return;
    }

    nlohmann::json best;
    std::vector<int> bestVer = ParseVersion(COOP_VERSION);
    auto releases = nlohmann::json::parse(body);
    for (auto& r : releases) {
        if (r.value("draft", false) || !r.contains("tag_name")) {
            continue;
        }
        auto ver = ParseVersion(r["tag_name"].get<std::string>());
        if (ver > bestVer) {
            bestVer = ver;
            best = r;
        }
    }

    if (best.is_null()) {
        SPDLOG_INFO("Update check: up to date (v" COOP_VERSION ")");
        if (manual) {
            Notice(L"You have the newest version (" COOP_VERSION_LABEL ").", MB_ICONINFORMATION);
        }
        return;
    }

    std::string tag = best["tag_name"].get<std::string>();
    std::string skipped = CVarGetString("gCoopSkippedUpdate", "");
    if (!manual && skipped == tag) {
        SPDLOG_INFO("Update check: {} is available but was skipped", tag);
        return;
    }
    std::string name = TextField(best, "name");
    if (name.empty()) {
        name = tag;
    }
    std::string page = TextField(best, "html_url");
    if (page.empty()) {
        page = "https://github.com/" COOP_GITHUB_REPO "/releases";
    }
    std::string setupUrl;
    std::string setupChecksum;
    if (best.contains("assets")) {
        for (auto& a : best["assets"]) {
            std::string an = TextField(a, "name");
            if (an.size() >= 9 && _stricmp(an.c_str() + an.size() - 9, "Setup.exe") == 0) {
                setupUrl = TextField(a, "browser_download_url");
                setupChecksum = TextField(a, "digest");
            }
        }
    }
    bool wine = RunningUnderWine();
    // Only a download that can be checked is installed from here
    bool canInstall = !wine && !setupUrl.empty() && (setupChecksum.compare(0, 7, "sha256:") == 0);

    std::wstring msg = L"A new version is available: " + Widen(name) + L"\n(you have " COOP_VERSION_LABEL L")\n\n";
    if (!canInstall) {
        msg += L"Open the download page now? Get the zip for Windows there and unpack it over this game's folder. Your "
               L"settings, saves and game data are kept.\n\n"
               L"Yes = open the page\n";
    } else {
        msg += L"Update now? The game closes, updates itself (your settings, saves and game data are kept) and "
               L"starts again.\n\n"
               L"Yes = update now\n";
    }
    msg += L"No = remind me next time\nCancel = skip this version";

    int answer = MessageBoxW(nullptr, msg.c_str(), L"" COOP_PRODUCT_NAME L" - update available",
                             MB_YESNOCANCEL | MB_ICONINFORMATION | MB_TOPMOST | MB_SETFOREGROUND);
    if (answer == IDCANCEL) {
        CVarSetString("gCoopSkippedUpdate", tag.c_str());
        CVarSave();
        return;
    }
    if (answer != IDYES) {
        return;
    }

    if (!canInstall) {
        ShellExecuteW(nullptr, L"open", Widen(page).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }

    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    std::wstring setupPath = std::wstring(temp) + L"StarshipCoopUnleashed-Setup-" + Widen(tag) + L".exe";
    SPDLOG_INFO("Update check: downloading {}", setupUrl);
    std::wstring problem;
    int dl = HttpGet(Widen(setupUrl), nullptr, setupPath);
    if (dl != 200) {
        problem = L"The update couldn't be downloaded (" + std::to_wstring(dl) + L").";
    } else if (_stricmp(FileChecksum(setupPath).c_str(), setupChecksum.c_str()) != 0) {
        problem = L"The downloaded file is incomplete or not the one GitHub lists, so it wasn't installed.";
    }
    if (!problem.empty()) {
        SPDLOG_WARN("Update check: not installed (status {}, GitHub lists {})", dl, setupChecksum);
        _wremove(setupPath.c_str());
        Notice(problem + L" Opening the download page instead.", MB_ICONWARNING);
        ShellExecuteW(nullptr, L"open", Widen(page).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }

    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring dir(exePath);
    dir = dir.substr(0, dir.find_last_of(L"\\/"));
    std::wstring args = L"/UPDATE \"/D=" + dir + L"\"";
    HINSTANCE r = ShellExecuteW(nullptr, L"open", setupPath.c_str(), args.c_str(), dir.c_str(), SW_SHOWNORMAL);
    if ((INT_PTR)r <= 32) {
        Notice(L"The update installer couldn't be started. Opening the download page instead.", MB_ICONWARNING);
        ShellExecuteW(nullptr, L"open", Widen(page).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    SPDLOG_INFO("Update check: installer started, closing the game");
    CVarSave();
    spdlog::default_logger()->flush();
    TerminateProcess(GetCurrentProcess(), 0); // the installer waits for this, then updates and restarts the game
}

void CheckThread(bool manual) {
    // An error that gets out of a thread closes the whole game, so none may, whatever GitHub's answer looks like
    try {
        CheckForUpdate(manual);
    } catch (const std::exception& e) {
        SPDLOG_WARN("Update check: couldn't read GitHub's answer: {}", e.what());
        if (manual) {
            Notice(L"Couldn't check for updates: GitHub's answer couldn't be read. Please try again later.",
                   MB_ICONWARNING);
        }
    }
    sChecking = false;
}

} // namespace

extern "C" void CoopUpdate_StartCheck(bool manual) {
    if (!manual && (CVarGetInteger("gCoopCheckUpdates", 1) == 0 || getenv("STARSHIP_COOP_AUTOTEST") != nullptr)) {
        return;
    }
    if (sChecking.exchange(true)) {
        return;
    }
    std::thread(CheckThread, manual).detach();
}

#else
extern "C" void CoopUpdate_StartCheck(bool manual) {
    // Linux / macOS builds: no updater (the Steam Deck package runs the Windows build under Proton)
}
#endif
