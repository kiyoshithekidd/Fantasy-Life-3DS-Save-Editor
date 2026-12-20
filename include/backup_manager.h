#pragma once

#include "fantasy_life_save.h"

#include <string>
#include <vector>

struct FlStoragePaths {
    std::string rootDir;
    std::string backupsDir;
};

FlStoragePaths defaultFlPaths();
FlStoragePaths makeFlPaths(const std::string& rootDir);

struct FlBackupRecord {
    std::string folderName;
    std::string fullPath;
    char timestamp[24];
    char label[64];
    SaveRegion region;
    u32 extdataId;
    bool complete;
    bool isPreRestore;
    char fileSha256[FL_FILE_COUNT][65];

    FlBackupRecord();
};

struct FlOpResult {
    bool ok;
    char message[192];

    FlOpResult();
};

void computeExtDataSha256(const RawExtDataSet& raw, char outHex[FL_FILE_COUNT][65]);
void formatFlTimestampDisplay(const char* yyyymmddHhmmss, char* out, size_t outSize);

bool createFullExtDataBackup(const FlStoragePaths& paths,
                             const SaveSourceInfo& src,
                             const RawExtDataSet& raw,
                             const char* tagPrefix,
                             FlBackupRecord& outRecord,
                             std::string& outError);

bool ensureSessionBackup(const FlStoragePaths& paths,
                         const SaveSourceInfo& src,
                         const RawExtDataSet& raw,
                         bool& inOutSessionBackedUp,
                         std::string& inOutSessionBackupDir,
                         FlBackupRecord& outRecord,
                         std::string& outError);

void listExtDataBackups(const FlStoragePaths& paths,
                        SaveRegion filterRegion,
                        std::vector<FlBackupRecord>& outBackups);

bool verifyBackupSet(const FlBackupRecord& rec, RawExtDataSet& outRaw, std::string& outError);

FlOpResult restoreFullExtDataBackup(const FlStoragePaths& paths,
                                    const SaveSourceInfo& target,
                                    const RawExtDataSet& currentTargetRaw,
                                    const FlBackupRecord& backup);
