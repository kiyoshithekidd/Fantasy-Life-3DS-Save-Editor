#include "save_backend.h"

#include "sha256.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#define FL_MKDIR(p) _mkdir(p)
#else
#define FL_MKDIR(p) mkdir((p), 0777)
#endif

static bool isDirectoryPath(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return false;
    return S_ISDIR(st.st_mode);
}

static bool fileExistsPath(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return false;
    return S_ISREG(st.st_mode);
}

static bool containsCaseInsensitive(const char* haystack, const char* needle) {
    if (!haystack || !needle) return false;
    size_t nlen = strlen(needle);
    if (nlen == 0) return true;
    for (const char* p = haystack; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i]) {
            char a = p[i];
            char b = needle[i];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) break;
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

static SaveRegion inferRegionFromFolderName(const char* name, u32& outId) {
    if (containsCaseInsensitive(name, "1132")) {
        outId = FL_EXTDATA_ID_USA;
        return REGION_USA;
    }
    if (containsCaseInsensitive(name, "1131")) {
        outId = FL_EXTDATA_ID_EUR;
        return REGION_EUR;
    }
    if (containsCaseInsensitive(name, "06D2")) {
        outId = FL_EXTDATA_ID_JPN;
        return REGION_JPN;
    }
    outId = FL_EXTDATA_ID_USA;
    return REGION_USA;
}

static bool readWholeFileStdio(const std::string& path, std::vector<u8>& outData) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return false;
    }
    long sz = ftell(f);
    if (sz < 0) {
        fclose(f);
        return false;
    }
    rewind(f);
    outData.resize((size_t)sz);
    if (sz > 0) {
        size_t rd = fread(outData.data(), 1, (size_t)sz, f);
        if (rd != (size_t)sz) {
            fclose(f);
            outData.clear();
            return false;
        }
    }
    fclose(f);
    return true;
}

SafeExtDataArchive::SafeExtDataArchive(u32 extdataId) : mArchive(0) {
#ifndef HOST_TEST
    u32 binaryPath[3] = { MEDIATYPE_SD, extdataId, 0 };
    FS_Path fsPath = { PATH_BINARY, sizeof(binaryPath), binaryPath };
    Result res = FSUSER_OpenArchive(&mArchive, ARCHIVE_EXTDATA, fsPath);
    if (R_FAILED(res)) {
        mArchive = 0;
    }
#else
    (void)extdataId;
#endif
}

SafeExtDataArchive::~SafeExtDataArchive() {
#ifndef HOST_TEST
    if (mArchive != 0) {
        FSUSER_CloseArchive(mArchive);
        mArchive = 0;
    }
#endif
}

void discoverCheckpointExtDataAt(const char* checkpointExtDataRoot, std::vector<SaveSourceInfo>& outSources) {
    if (!checkpointExtDataRoot || !isDirectoryPath(checkpointExtDataRoot)) return;

    DIR* rootDir = opendir(checkpointExtDataRoot);
    if (!rootDir) return;

    struct dirent* titleEnt = nullptr;
    while ((titleEnt = readdir(rootDir)) != nullptr) {
        if (titleEnt->d_name[0] == '.') continue;
        bool match = containsCaseInsensitive(titleEnt->d_name, "1132") ||
                     containsCaseInsensitive(titleEnt->d_name, "1131") ||
                     containsCaseInsensitive(titleEnt->d_name, "06D2") ||
                     containsCaseInsensitive(titleEnt->d_name, "Fantasy Life");
        if (!match) continue;

        std::string titlePath = std::string(checkpointExtDataRoot) + "/" + titleEnt->d_name;
        if (!isDirectoryPath(titlePath)) continue;

        u32 extId = 0;
        SaveRegion reg = inferRegionFromFolderName(titleEnt->d_name, extId);

        DIR* subDir = opendir(titlePath.c_str());
        if (!subDir) continue;

        struct dirent* dumpEnt = nullptr;
        while ((dumpEnt = readdir(subDir)) != nullptr) {
            if (dumpEnt->d_name[0] == '.') continue;
            std::string dumpPath = titlePath + "/" + dumpEnt->d_name;
            if (!isDirectoryPath(dumpPath)) continue;
            if (!fileExistsPath(dumpPath + "/fl_ext0.fsd")) continue;

            SaveSourceInfo info;
            info.type = SOURCE_CHECKPOINT_FOLDER;
            info.region = reg;
            info.extdataId = extId;
            snprintf(info.label, sizeof(info.label), "Checkpoint: %.48s", dumpEnt->d_name);
            snprintf(info.subLabel, sizeof(info.subLabel), "%s (0x%08X)", flGetRegionCode(reg), (unsigned)extId);
            snprintf(info.dirPath, sizeof(info.dirPath), "%.255s", dumpPath.c_str());
            outSources.push_back(info);
        }
        closedir(subDir);
    }
    closedir(rootDir);
}

void discoverTestFolderAt(const char* testDirPath, std::vector<SaveSourceInfo>& outSources) {
    if (!testDirPath || !isDirectoryPath(testDirPath)) return;
    if (!fileExistsPath(std::string(testDirPath) + "/fl_ext0.fsd")) return;

    SaveSourceInfo info;
    info.type = SOURCE_TEST_FOLDER;
    info.region = REGION_USA;
    info.extdataId = FL_EXTDATA_ID_USA;
    snprintf(info.label, sizeof(info.label), "Test Folder");
    snprintf(info.subLabel, sizeof(info.subLabel), "%.95s", testDirPath);
    snprintf(info.dirPath, sizeof(info.dirPath), "%.255s", testDirPath);
    outSources.push_back(info);
}

void discoverSaveSources(std::vector<SaveSourceInfo>& outSources) {
    outSources.clear();

#ifndef HOST_TEST
    // 1. Live 3DS ExtData (covers both physical cartridge and digital installs)
    struct RegionCandidate {
        SaveRegion reg;
        u32 extdataId;
        const char* label;
    };
    static const RegionCandidate kRegions[] = {
        { REGION_USA, FL_EXTDATA_ID_USA, "Fantasy Life Live ExtData (USA)" },
        { REGION_EUR, FL_EXTDATA_ID_EUR, "Fantasy Life Live ExtData (EUR)" },
        { REGION_JPN, FL_EXTDATA_ID_JPN, "Fantasy Life Live ExtData (JPN)" }
    };

    for (size_t i = 0; i < sizeof(kRegions) / sizeof(kRegions[0]); i++) {
        SafeExtDataArchive arch(kRegions[i].extdataId);
        if (arch.isOpen()) {
            SaveSourceInfo info;
            info.type = SOURCE_EXTDATA_LIVE;
            info.region = kRegions[i].reg;
            info.extdataId = kRegions[i].extdataId;
            snprintf(info.label, sizeof(info.label), "%s", kRegions[i].label);
            snprintf(info.subLabel, sizeof(info.subLabel), "ARCHIVE_EXTDATA 0x%08X", (unsigned)kRegions[i].extdataId);
            outSources.push_back(info);
        }
    }

    // 2. Checkpoint exported ExtData folders on SD
    discoverCheckpointExtDataAt("sdmc:/3ds/Checkpoint/extdata", outSources);
    // 3. Dedicated local test folder on SD
    discoverTestFolderAt("sdmc:/3ds/FantasyLifeSaveEditor/test_save", outSources);
#endif
}

bool loadRawExtDataFromDir(const char* dirPath, RawExtDataSet& outRaw) {
    outRaw = RawExtDataSet();
    if (!dirPath || !isDirectoryPath(dirPath)) {
        snprintf(outRaw.errorMessage, sizeof(outRaw.errorMessage), "Save folder not found.");
        return false;
    }

    int found = 0;
    for (int i = 0; i < FL_FILE_COUNT; i++) {
        std::string full = std::string(dirPath) + "/" + FL_EXTDATA_FILES[i];
        if (readWholeFileStdio(full, outRaw.files[i])) {
            outRaw.present[i] = true;
            found++;
        } else {
            outRaw.present[i] = false;
        }
    }

    if (found == 0) {
        snprintf(outRaw.errorMessage, sizeof(outRaw.errorMessage), "No Fantasy Life .fsd files found in folder.");
        return false;
    }

    outRaw.loaded = true;
    return true;
}

bool loadRawExtDataSet(const SaveSourceInfo& src, RawExtDataSet& outRaw) {
    if (src.type == SOURCE_CHECKPOINT_FOLDER || src.type == SOURCE_TEST_FOLDER) {
        return loadRawExtDataFromDir(src.dirPath, outRaw);
    }

    outRaw = RawExtDataSet();
#ifndef HOST_TEST
    if (src.type == SOURCE_EXTDATA_LIVE) {
        SafeExtDataArchive arch(src.extdataId);
        if (!arch.isOpen()) {
            snprintf(outRaw.errorMessage, sizeof(outRaw.errorMessage),
                     "Could not open ExtData archive 0x%08X.", (unsigned)src.extdataId);
            return false;
        }

        int found = 0;
        for (int i = 0; i < FL_FILE_COUNT; i++) {
            char relPath[64];
            snprintf(relPath, sizeof(relPath), "/%s", FL_EXTDATA_FILES[i]);
            Handle fh = 0;
            Result res = FSUSER_OpenFile(&fh, arch.get(), fsMakePath(PATH_ASCII, relPath), FS_OPEN_READ, 0);
            if (R_FAILED(res)) {
                outRaw.present[i] = false;
                continue;
            }
            u64 fsize = 0;
            res = FSFILE_GetSize(fh, &fsize);
            if (R_FAILED(res) || fsize > 1024u * 1024u) {
                FSFILE_Close(fh);
                outRaw.present[i] = false;
                continue;
            }
            outRaw.files[i].resize((size_t)fsize);
            u32 bytesRead = 0;
            res = FSFILE_Read(fh, &bytesRead, 0, outRaw.files[i].data(), (u32)fsize);
            FSFILE_Close(fh);
            if (R_FAILED(res) || bytesRead != (u32)fsize) {
                outRaw.files[i].clear();
                outRaw.present[i] = false;
                continue;
            }
            outRaw.present[i] = true;
            found++;
        }

        if (found == 0) {
            snprintf(outRaw.errorMessage, sizeof(outRaw.errorMessage),
                     "ExtData archive 0x%08X opened, but no .fsd files were readable.",
                     (unsigned)src.extdataId);
            return false;
        }
        outRaw.loaded = true;
        return true;
    }
#endif
    snprintf(outRaw.errorMessage, sizeof(outRaw.errorMessage), "Unsupported save source.");
    return false;
}

bool ensureDirTree(const std::string& dirPath) {
    if (dirPath.empty()) return false;
    if (isDirectoryPath(dirPath)) return true;

    std::string normalized = dirPath;
    for (size_t i = 0; i < normalized.size(); i++) {
        if (normalized[i] == '\\') normalized[i] = '/';
    }
    while (normalized.size() > 1 && normalized.back() == '/') {
        normalized.pop_back();
    }

    size_t pos = 0;
    size_t colon = normalized.find(':');
    if (colon != std::string::npos) {
        pos = colon + 1;
        if (pos < normalized.size() && normalized[pos] == '/') pos++;
    } else if (!normalized.empty() && normalized[0] == '/') {
        pos = 1;
    }

    while (pos <= normalized.size()) {
        size_t slash = normalized.find('/', pos);
        std::string sub = (slash == std::string::npos) ? normalized : normalized.substr(0, slash);
        if (!sub.empty() && !isDirectoryPath(sub)) {
            if (FL_MKDIR(sub.c_str()) != 0 && errno != EEXIST) {
                if (!isDirectoryPath(sub)) return false;
            }
        }
        if (slash == std::string::npos) break;
        pos = slash + 1;
    }

    return isDirectoryPath(normalized);
}

bool writeWholeFileAndVerifySha256(const std::string& path,
                                   const std::vector<u8>& data,
                                   const char expectedHex[65]) {
    std::string tmpPath = path + ".tmp";
    FILE* f = fopen(tmpPath.c_str(), "wb");
    if (!f) return false;

    if (!data.empty()) {
        size_t wr = fwrite(data.data(), 1, data.size(), f);
        if (wr != data.size()) {
            fclose(f);
            remove(tmpPath.c_str());
            return false;
        }
    }
    bool flushOk = (fflush(f) == 0);
    fclose(f);
    if (!flushOk) {
        remove(tmpPath.c_str());
        return false;
    }

    std::vector<u8> readBack;
    if (!readWholeFileStdio(tmpPath, readBack) || readBack.size() != data.size()) {
        remove(tmpPath.c_str());
        return false;
    }

    char actualHex[65];
    sha256Hex(readBack.data(), readBack.size(), actualHex);
    if (!sha256HexEqual(actualHex, expectedHex)) {
        remove(tmpPath.c_str());
        return false;
    }

    remove(path.c_str());
    if (rename(tmpPath.c_str(), path.c_str()) != 0) {
        remove(tmpPath.c_str());
        return false;
    }
    return true;
}

bool writeRawExtDataSet(const SaveSourceInfo& target,
                        const RawExtDataSet& newRaw,
                        const char expectedSha256[FL_FILE_COUNT][65],
                        std::string& outError) {
    for (int i = 0; i < FL_FILE_COUNT; i++) {
        if (!newRaw.present[i] || newRaw.files[i].size() != FL_FSD_FILE_SIZE) {
            outError = std::string("Refusing write: missing or invalid ") + FL_EXTDATA_FILES[i];
            return false;
        }
    }

    if (target.type == SOURCE_CHECKPOINT_FOLDER || target.type == SOURCE_TEST_FOLDER) {
        if (!ensureDirTree(target.dirPath)) {
            outError = "Target folder could not be created.";
            return false;
        }
        for (int i = 0; i < FL_FILE_COUNT; i++) {
            std::string full = std::string(target.dirPath) + "/" + FL_EXTDATA_FILES[i];
            if (!writeWholeFileAndVerifySha256(full, newRaw.files[i], expectedSha256[i])) {
                outError = std::string("Write/verify failed for ") + FL_EXTDATA_FILES[i];
                return false;
            }
        }
        outError.clear();
        return true;
    }

#ifndef HOST_TEST
    if (target.type == SOURCE_EXTDATA_LIVE) {
        SafeExtDataArchive arch(target.extdataId);
        if (!arch.isOpen()) {
            outError = "Could not open live ExtData archive for writing.";
            return false;
        }

        for (int i = 0; i < FL_FILE_COUNT; i++) {
            char relPath[64];
            snprintf(relPath, sizeof(relPath), "/%s", FL_EXTDATA_FILES[i]);
            FS_Path fsRel = fsMakePath(PATH_ASCII, relPath);

            Handle fh = 0;
            Result res = FSUSER_OpenFile(&fh, arch.get(), fsRel, FS_OPEN_WRITE, 0);
            if (R_FAILED(res)) {
                // File might not exist yet; create it with exact ExtData file size
                FSUSER_CreateFile(arch.get(), fsRel, 0, (u64)newRaw.files[i].size());
                res = FSUSER_OpenFile(&fh, arch.get(), fsRel, FS_OPEN_WRITE, 0);
            }
            if (R_FAILED(res)) {
                outError = std::string("Could not open ExtData file for write: ") + FL_EXTDATA_FILES[i];
                return false;
            }

            u64 curSize = 0;
            if (R_SUCCEEDED(FSFILE_GetSize(fh, &curSize)) && curSize != (u64)newRaw.files[i].size()) {
                FSFILE_SetSize(fh, (u64)newRaw.files[i].size());
            }

            u32 bytesWritten = 0;
            res = FSFILE_Write(fh, &bytesWritten, 0,
                               newRaw.files[i].data(), (u32)newRaw.files[i].size(),
                               FS_WRITE_FLUSH);
            FSFILE_Close(fh);

            if (R_FAILED(res) || bytesWritten != (u32)newRaw.files[i].size()) {
                outError = std::string("ExtData write failed for ") + FL_EXTDATA_FILES[i];
                return false;
            }

            // Read-back SHA-256 verification
            Handle rh = 0;
            res = FSUSER_OpenFile(&rh, arch.get(), fsRel, FS_OPEN_READ, 0);
            if (R_FAILED(res)) {
                outError = std::string("Read-back open failed for ") + FL_EXTDATA_FILES[i];
                return false;
            }
            std::vector<u8> verifyBuf(newRaw.files[i].size());
            u32 bytesRead = 0;
            res = FSFILE_Read(rh, &bytesRead, 0, verifyBuf.data(), (u32)verifyBuf.size());
            FSFILE_Close(rh);

            if (R_FAILED(res) || bytesRead != (u32)verifyBuf.size()) {
                outError = std::string("Read-back failed for ") + FL_EXTDATA_FILES[i];
                return false;
            }
            char actualHex[65];
            sha256Hex(verifyBuf.data(), verifyBuf.size(), actualHex);
            if (!sha256HexEqual(actualHex, expectedSha256[i])) {
                outError = std::string("ExtData SHA-256 verify mismatch: ") + FL_EXTDATA_FILES[i];
                return false;
            }
        }

        outError.clear();
        return true;
    }
#endif

    outError = "Unsupported write target.";
    return false;
}
