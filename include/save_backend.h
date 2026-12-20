#pragma once

#include "fantasy_life_save.h"

#include <string>
#include <vector>

class SafeExtDataArchive {
private:
    FS_Archive mArchive;
public:
    explicit SafeExtDataArchive(u32 extdataId);
    ~SafeExtDataArchive();

    FS_Archive get() const { return mArchive; }
    bool isOpen() const { return mArchive != 0; }

    SafeExtDataArchive(const SafeExtDataArchive&) = delete;
    SafeExtDataArchive& operator=(const SafeExtDataArchive&) = delete;
};

void discoverCheckpointExtDataAt(const char* checkpointExtDataRoot, std::vector<SaveSourceInfo>& outSources);
void discoverTestFolderAt(const char* testDirPath, std::vector<SaveSourceInfo>& outSources);
void discoverSaveSources(std::vector<SaveSourceInfo>& outSources);

bool loadRawExtDataFromDir(const char* dirPath, RawExtDataSet& outRaw);
bool loadRawExtDataSet(const SaveSourceInfo& src, RawExtDataSet& outRaw);

bool ensureDirTree(const std::string& dirPath);
bool writeWholeFileAndVerifySha256(const std::string& path,
                                   const std::vector<u8>& data,
                                   const char expectedHex[65]);
bool writeRawExtDataSet(const SaveSourceInfo& target,
                        const RawExtDataSet& newRaw,
                        const char expectedSha256[FL_FILE_COUNT][65],
                        std::string& outError);
