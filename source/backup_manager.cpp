#include "backup_manager.h"

#include "save_backend.h"
#include "sha256.h"

#include <algorithm>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

FlBackupRecord::FlBackupRecord()
    : region(REGION_UNKNOWN), extdataId(0), complete(false), isPreRestore(false) {
    timestamp[0] = '\0';
    label[0] = '\0';
    for (int i = 0; i < FL_FILE_COUNT; i++) {
        fileSha256[i][0] = '\0';
    }
}

FlOpResult::FlOpResult() : ok(false) {
    message[0] = '\0';
}

FlStoragePaths defaultFlPaths() {
    return makeFlPaths("sdmc:/3ds/FantasyLifeSaveEditor");
}

FlStoragePaths makeFlPaths(const std::string& rootDir) {
    FlStoragePaths p;
    p.rootDir = rootDir;
    p.backupsDir = rootDir + "/backups";
    return p;
}

void computeExtDataSha256(const RawExtDataSet& raw, char outHex[FL_FILE_COUNT][65]) {
    for (int i = 0; i < FL_FILE_COUNT; i++) {
        if (raw.present[i] && !raw.files[i].empty()) {
            sha256Hex(raw.files[i].data(), raw.files[i].size(), outHex[i]);
        } else {
            outHex[i][0] = '\0';
        }
    }
}

static void makeNowTimestamp(char out[24]) {
    time_t now = time(nullptr);
    struct tm tmv;
    memset(&tmv, 0, sizeof(tmv));
#ifdef _WIN32
    localtime_s(&tmv, &now);
#else
    localtime_r(&now, &tmv);
#endif
    if (strftime(out, 24, "%Y%m%d-%H%M%S", &tmv) == 0) {
        snprintf(out, 24, "20260101-000000");
    }
}

void formatFlTimestampDisplay(const char* ts, char* out, size_t outSize) {
    if (!ts || strlen(ts) < 15) {
        snprintf(out, outSize, "%s", ts ? ts : "unknown");
        return;
    }
    snprintf(out, outSize, "%.4s-%.2s-%.2s %.2s:%.2s:%.2s",
             ts + 0, ts + 4, ts + 6, ts + 9, ts + 11, ts + 13);
}

static bool writeManifestFile(const std::string& manifestPath, const FlBackupRecord& rec) {
    FILE* f = fopen(manifestPath.c_str(), "wb");
    if (!f) return false;
    fprintf(f, "version=1\n");
    fprintf(f, "timestamp=%s\n", rec.timestamp);
    fprintf(f, "label=%s\n", rec.label);
    fprintf(f, "region=%s\n", flGetRegionCode(rec.region));
    fprintf(f, "extdata_id=%08X\n", (unsigned)rec.extdataId);
    fprintf(f, "pre_restore=%d\n", rec.isPreRestore ? 1 : 0);
    for (int i = 0; i < FL_FILE_COUNT; i++) {
        fprintf(f, "sha256_%d=%s\n", i, rec.fileSha256[i]);
    }
    bool ok = (fflush(f) == 0);
    fclose(f);
    return ok;
}

static SaveRegion parseRegionCode(const char* s) {
    if (!s) return REGION_UNKNOWN;
    if (strcmp(s, "USA") == 0) return REGION_USA;
    if (strcmp(s, "EUR") == 0) return REGION_EUR;
    if (strcmp(s, "JPN") == 0) return REGION_JPN;
    return REGION_UNKNOWN;
}

static bool loadManifestFile(const std::string& backupDir, const std::string& folderName, FlBackupRecord& outRec) {
    outRec = FlBackupRecord();
    outRec.folderName = folderName;
    outRec.fullPath = backupDir;

    std::string mpath = backupDir + "/manifest.txt";
    FILE* f = fopen(mpath.c_str(), "rb");
    if (!f) return false;

    char line[256];
    int shaCount = 0;
    while (fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char* k = line;
        const char* v = eq + 1;

        if (strcmp(k, "timestamp") == 0) {
            snprintf(outRec.timestamp, sizeof(outRec.timestamp), "%.23s", v);
        } else if (strcmp(k, "label") == 0) {
            snprintf(outRec.label, sizeof(outRec.label), "%.63s", v);
        } else if (strcmp(k, "region") == 0) {
            outRec.region = parseRegionCode(v);
        } else if (strcmp(k, "extdata_id") == 0) {
            unsigned id = 0;
            if (sscanf(v, "%x", &id) == 1) outRec.extdataId = (u32)id;
        } else if (strcmp(k, "pre_restore") == 0) {
            outRec.isPreRestore = (atoi(v) != 0);
        } else if (strncmp(k, "sha256_", 7) == 0) {
            int idx = atoi(k + 7);
            if (idx >= 0 && idx < FL_FILE_COUNT && isValidSha256Hex(v)) {
                snprintf(outRec.fileSha256[idx], sizeof(outRec.fileSha256[idx]), "%s", v);
                shaCount++;
            }
        }
    }
    fclose(f);
    outRec.complete = (shaCount == FL_FILE_COUNT);
    return outRec.complete;
}

bool createFullExtDataBackup(const FlStoragePaths& paths,
                             const SaveSourceInfo& src,
                             const RawExtDataSet& raw,
                             const char* tagPrefix,
                             FlBackupRecord& outRecord,
                             std::string& outError) {
    outRecord = FlBackupRecord();
    if (!raw.loaded) {
        outError = "Cannot back up: ExtData not loaded.";
        return false;
    }
    for (int i = 0; i < FL_FILE_COUNT; i++) {
        if (!raw.present[i] || raw.files[i].size() != FL_FSD_FILE_SIZE) {
            outError = "Cannot back up: incomplete 6-file ExtData set.";
            return false;
        }
    }

    if (!ensureDirTree(paths.backupsDir)) {
        outError = "Failed to create backups directory on SD.";
        return false;
    }

    char ts[24];
    makeNowTimestamp(ts);

    std::string prefix = (tagPrefix && tagPrefix[0]) ? (std::string(tagPrefix) + "-") : "";
    std::string baseName = prefix + ts;
    std::string folderName = baseName;
    std::string fullPath = paths.backupsDir + "/" + folderName;

    // Avoid overwriting if two backups happen in the same second
    struct stat st;
    int suffix = 1;
    while (stat(fullPath.c_str(), &st) == 0 && suffix < 100) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%s-%02d", baseName.c_str(), suffix++);
        folderName = buf;
        fullPath = paths.backupsDir + "/" + folderName;
    }

    if (!ensureDirTree(fullPath)) {
        outError = "Failed to create timestamped backup folder.";
        return false;
    }

    outRecord.folderName = folderName;
    outRecord.fullPath = fullPath;
    snprintf(outRecord.timestamp, sizeof(outRecord.timestamp), "%s", ts);
    snprintf(outRecord.label, sizeof(outRecord.label), "%.63s", src.label);
    outRecord.region = src.region;
    outRecord.extdataId = src.extdataId;
    outRecord.isPreRestore = (tagPrefix && strcmp(tagPrefix, "pre-restore") == 0);
    computeExtDataSha256(raw, outRecord.fileSha256);

    for (int i = 0; i < FL_FILE_COUNT; i++) {
        std::string fpath = fullPath + "/" + FL_EXTDATA_FILES[i];
        if (!writeWholeFileAndVerifySha256(fpath, raw.files[i], outRecord.fileSha256[i])) {
            outError = std::string("Backup write/verify failed for ") + FL_EXTDATA_FILES[i];
            return false;
        }
    }

    if (!writeManifestFile(fullPath + "/manifest.txt", outRecord)) {
        outError = "Failed to write backup manifest.txt.";
        return false;
    }

    outRecord.complete = true;
    outError.clear();
    return true;
}

bool ensureSessionBackup(const FlStoragePaths& paths,
                         const SaveSourceInfo& src,
                         const RawExtDataSet& raw,
                         bool& inOutSessionBackedUp,
                         std::string& inOutSessionBackupDir,
                         FlBackupRecord& outRecord,
                         std::string& outError) {
    if (inOutSessionBackedUp && !inOutSessionBackupDir.empty()) {
        outError.clear();
        return true;
    }
    if (!createFullExtDataBackup(paths, src, raw, "auto", outRecord, outError)) {
        return false;
    }
    inOutSessionBackedUp = true;
    inOutSessionBackupDir = outRecord.fullPath;
    return true;
}

void listExtDataBackups(const FlStoragePaths& paths,
                        SaveRegion filterRegion,
                        std::vector<FlBackupRecord>& outBackups) {
    outBackups.clear();
    DIR* dir = opendir(paths.backupsDir.c_str());
    if (!dir) return;

    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        if (ent->d_name[0] == '.') continue;
        std::string full = paths.backupsDir + "/" + ent->d_name;
        FlBackupRecord rec;
        if (loadManifestFile(full, ent->d_name, rec)) {
            if (filterRegion == REGION_UNKNOWN || rec.region == filterRegion) {
                outBackups.push_back(rec);
            }
        }
    }
    closedir(dir);

    std::sort(outBackups.begin(), outBackups.end(), [](const FlBackupRecord& a, const FlBackupRecord& b) {
        return strcmp(a.timestamp, b.timestamp) > 0; // newest first
    });
}

bool verifyBackupSet(const FlBackupRecord& rec, RawExtDataSet& outRaw, std::string& outError) {
    if (!loadRawExtDataFromDir(rec.fullPath.c_str(), outRaw)) {
        outError = "Backup folder could not be read.";
        return false;
    }
    for (int i = 0; i < FL_FILE_COUNT; i++) {
        if (!outRaw.present[i] || outRaw.files[i].size() != FL_FSD_FILE_SIZE) {
            outError = std::string("Backup missing or wrong size: ") + FL_EXTDATA_FILES[i];
            return false;
        }
        char actualHex[65];
        sha256Hex(outRaw.files[i].data(), outRaw.files[i].size(), actualHex);
        if (!sha256HexEqual(actualHex, rec.fileSha256[i])) {
            outError = std::string("Backup SHA-256 mismatch: ") + FL_EXTDATA_FILES[i];
            return false;
        }
        u32 sc = 0, cc = 0;
        std::string crcErr;
        if (!flVerifyFsdBuffer(outRaw.files[i], sc, cc, crcErr)) {
            outError = std::string("Backup CRC invalid: ") + FL_EXTDATA_FILES[i];
            return false;
        }
    }
    outError.clear();
    return true;
}

FlOpResult restoreFullExtDataBackup(const FlStoragePaths& paths,
                                    const SaveSourceInfo& target,
                                    const RawExtDataSet& currentTargetRaw,
                                    const FlBackupRecord& backup) {
    FlOpResult res;

    // 1. Verify every byte of the chosen backup BEFORE touching the target
    RawExtDataSet backupRaw;
    std::string err;
    if (!verifyBackupSet(backup, backupRaw, err)) {
        snprintf(res.message, sizeof(res.message), "Restore aborted: %.160s", err.c_str());
        return res;
    }

    // 2. Create a pre-restore safety snapshot of the current ExtData first
    FlBackupRecord snapRec;
    if (currentTargetRaw.loaded) {
        if (!createFullExtDataBackup(paths, target, currentTargetRaw, "pre-restore", snapRec, err)) {
            snprintf(res.message, sizeof(res.message), "Pre-restore snapshot failed: %.150s", err.c_str());
            return res;
        }
    }

    // 3. Write all 6 files back to target and verify SHA-256
    if (!writeRawExtDataSet(target, backupRaw, backup.fileSha256, err)) {
        snprintf(res.message, sizeof(res.message), "Restore write failed: %.160s", err.c_str());
        return res;
    }

    res.ok = true;
    snprintf(res.message, sizeof(res.message), "Restored 6/6 files from %.40s!", backup.folderName.c_str());
    return res;
}
