// Android first-boot plumbing, called from main() before GameEngine::Create():
//  1. Extract the APK's appfs/ (config.yml, assets/, starship.o2r) into the app's external storage
//     dir, where libultraship's Context looks for everything. Android assets can't be enumerated
//     through SDL's RWops, so the gradle build writes appfs_index.txt (one relative path per line)
//     and this walks that list. A revision stamp (.appfs_rev) makes it a no-op on every boot after
//     the first; bump APPFS_REVISION when the shipped file set changes.
//  2. Find the player's Star Fox 64 ROM: if the app dir has no baserom.us.rev1.z64 yet, scan shared
//     storage for a 12 MB .z64 (magic 0x80371240 + internal name STARFOX64) and copy it in. The
//     existing GameExtractor flow then validates the checksum and generates sf64.o2r in-process,
//     exactly like the desktop build. No game data ships in the APK, ever.
#ifdef __ANDROID__

#include <SDL2/SDL.h>
#include <android/log.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <dirent.h>
#include <sys/stat.h>

#define APPFS_REVISION "1"
#define LOG_TAG "Starship"
#define ALOG(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

static const long long kSf64RomBytes = 12 * 1024 * 1024; // uncompressed .z64

static std::string sAppDir;

static bool make_dirs_for(const std::string& filePath) {
    for (size_t i = 1; i < filePath.size(); i++) {
        if (filePath[i] == '/') {
            std::string dir = filePath.substr(0, i);
            mkdir(dir.c_str(), 0770); // EEXIST is fine
        }
    }
    return true;
}

// One APK asset -> one file on disk, via SDL's asset-aware RWops.
static bool extract_asset(const std::string& assetPath, const std::string& dstPath) {
    SDL_RWops* in = SDL_RWFromFile(assetPath.c_str(), "rb");
    if (in == nullptr) {
        ALOG("appfs: missing asset %s", assetPath.c_str());
        return false;
    }
    make_dirs_for(dstPath);
    FILE* out = fopen(dstPath.c_str(), "wb");
    if (out == nullptr) {
        SDL_RWclose(in);
        ALOG("appfs: cannot write %s", dstPath.c_str());
        return false;
    }
    char buf[64 * 1024];
    size_t n;
    while ((n = SDL_RWread(in, buf, 1, sizeof(buf))) > 0) {
        fwrite(buf, 1, n, out);
    }
    fclose(out);
    SDL_RWclose(in);
    return true;
}

static void extract_appfs(void) {
    const std::string revPath = sAppDir + "/.appfs_rev";
    if (FILE* f = fopen(revPath.c_str(), "rb")) {
        char rev[16] = { 0 };
        fread(rev, 1, sizeof(rev) - 1, f);
        fclose(f);
        if (strcmp(rev, APPFS_REVISION) == 0) {
            return; // already extracted at this revision
        }
    }
    SDL_RWops* idx = SDL_RWFromFile("appfs_index.txt", "rb");
    if (idx == nullptr) {
        ALOG("appfs: no appfs_index.txt in APK - assets not staged?");
        return;
    }
    Sint64 size = SDL_RWsize(idx);
    std::string listing(size > 0 ? (size_t) size : 0, '\0');
    if (size > 0) {
        SDL_RWread(idx, listing.data(), 1, (size_t) size);
    }
    SDL_RWclose(idx);

    int files = 0;
    size_t pos = 0;
    while (pos < listing.size()) {
        size_t end = listing.find('\n', pos);
        if (end == std::string::npos) {
            end = listing.size();
        }
        std::string rel = listing.substr(pos, end - pos);
        pos = end + 1;
        while (!rel.empty() && (rel.back() == '\r' || rel.back() == ' ')) {
            rel.pop_back();
        }
        if (rel.empty()) {
            continue;
        }
        if (extract_asset("appfs/" + rel, sAppDir + "/" + rel)) {
            files++;
        }
    }
    if (FILE* f = fopen(revPath.c_str(), "wb")) {
        fputs(APPFS_REVISION, f);
        fclose(f);
    }
    ALOG("appfs: extracted %d files to %s (rev %s)", files, sAppDir.c_str(), APPFS_REVISION);
}

// True when the file starts with the big-endian z64 magic and carries Star Fox 64's internal name.
static bool is_sf64_rom(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (f == nullptr) {
        return false;
    }
    unsigned char header[0x40] = { 0 };
    size_t got = fread(header, 1, sizeof(header), f);
    fclose(f);
    if (got < sizeof(header)) {
        return false;
    }
    if (!(header[0] == 0x80 && header[1] == 0x37 && header[2] == 0x12 && header[3] == 0x40)) {
        return false;
    }
    return memcmp(&header[0x20], "STARFOX64", 9) == 0;
}

static bool copy_file(const std::string& src, const std::string& dst) {
    FILE* in = fopen(src.c_str(), "rb");
    if (in == nullptr) {
        return false;
    }
    FILE* out = fopen(dst.c_str(), "wb");
    if (out == nullptr) {
        fclose(in);
        return false;
    }
    char buf[256 * 1024];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        fwrite(buf, 1, n, out);
    }
    fclose(in);
    fclose(out);
    return true;
}

// Size-first scan (stat is nearly free), then the 64-byte header check. Skips the Android/ tree and
// dotdirs; depth-capped.
static bool scan_dir_for_rom(const std::string& path, int depth, std::string& outRom) {
    if (depth > 6) {
        return false;
    }
    DIR* dir = opendir(path.c_str());
    if (dir == nullptr) {
        return false;
    }
    struct dirent* e;
    while ((e = readdir(dir)) != nullptr) {
        if (e->d_name[0] == '.' || strcmp(e->d_name, "Android") == 0) {
            continue;
        }
        std::string child = path + "/" + e->d_name;
        struct stat st;
        if (stat(child.c_str(), &st) != 0) {
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            if (scan_dir_for_rom(child, depth + 1, outRom)) {
                closedir(dir);
                return true;
            }
        } else if (st.st_size == kSf64RomBytes && is_sf64_rom(child)) {
            outRom = child;
            closedir(dir);
            return true;
        }
    }
    closedir(dir);
    return false;
}

static void find_rom(void) {
    // The name GameExtractor::SelectGameFromUI would have given it. The checksum check downstream
    // decides which revision it actually is, so the filename is only a container.
    const std::string dstRom = sAppDir + "/baserom.us.rev1.z64";
    struct stat st;
    if (stat(dstRom.c_str(), &st) == 0) {
        return; // already in place from an earlier boot
    }
    std::string found;
    if (scan_dir_for_rom("/sdcard", 0, found)) {
        ALOG("rom: found %s, copying to %s", found.c_str(), dstRom.c_str());
        if (!copy_file(found, dstRom)) {
            ALOG("rom: copy failed");
        }
    } else {
        ALOG("rom: no Star Fox 64 .z64 found on /sdcard - drop your ROM anywhere in shared storage");
    }
}

extern "C" void Android_Bootstrap(void) {
    const char* appDir = SDL_AndroidGetExternalStoragePath();
    if (appDir == nullptr) {
        ALOG("bootstrap: SDL_AndroidGetExternalStoragePath returned null");
        return;
    }
    sAppDir = appDir;
    mkdir(sAppDir.c_str(), 0770);
    extract_appfs();
    find_rom();
}

#endif // __ANDROID__
