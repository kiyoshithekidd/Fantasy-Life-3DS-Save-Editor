#include "save_backend.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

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
