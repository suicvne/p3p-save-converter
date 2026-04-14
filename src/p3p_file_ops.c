#include "p3p_file_ops.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#define P3P_MKDIR(path) _mkdir(path)
#else
#include <unistd.h>
#define P3P_MKDIR(path) mkdir(path, 0755)
#endif

int P3PFileOps_PathJoin(char* pBuffer, size_t Capacity, const char* pLeft, const char* pRight) {
    int Written;
    size_t LeftLength;

    // Refuse invalid join requests up front so callers get a simple failure signal.
    if (pBuffer == NULL || pLeft == NULL || pRight == NULL || Capacity == 0) {
        return 0;
    }

    // Insert a slash only when the left side does not already end with one.
    LeftLength = strlen(pLeft);
    Written = snprintf(pBuffer,
                       Capacity,
                       "%s%s%s",
                       pLeft,
                       (LeftLength > 0 && pLeft[LeftLength - 1] == '/') ? "" : "/",
                       pRight);
    return Written > 0 && (size_t) Written < Capacity;
}

int P3PFileOps_BasenameEquals(const char* pPath, const char* pName) {
    const char* pBase;

    // Compare only the final path segment so callers can match filenames reliably.
    if (pPath == NULL || pName == NULL) {
        return 0;
    }

    pBase = strrchr(pPath, '/');
    pBase = (pBase == NULL) ? pPath : pBase + 1;
    return strcmp(pBase, pName) == 0;
}

int P3PFileOps_QueryPath(const char* pPath, P3PFileInfo* pInfo) {
    struct stat Stats;

    // Populate a small normalized view of the filesystem object for later checks.
    if (pPath == NULL || pInfo == NULL) {
        return 0;
    }

    memset(pInfo, 0, sizeof(*pInfo));
    if (stat(pPath, &Stats) != 0) {
        return 1;
    }

    pInfo->Exists = 1;
    pInfo->IsDirectory = (Stats.st_mode & S_IFDIR) != 0;
    pInfo->Size = pInfo->IsDirectory ? 0u : (size_t) Stats.st_size;
    return 1;
}

int P3PFileOps_EnsureDirectoryExists(const char* pPath, char* pReason, size_t ReasonCapacity) {
    P3PFileInfo Info;

    // Check whether the target already exists before attempting to create it.
    if (!P3PFileOps_QueryPath(pPath, &Info)) {
        snprintf(pReason, ReasonCapacity, "Failed to inspect path: %s", pPath);
        return 0;
    }

    if (Info.Exists) {
        if (Info.IsDirectory) {
            return 1;
        }

        snprintf(pReason, ReasonCapacity, "Output path exists but is not a directory: %s", pPath);
        return 0;
    }

    // Create the directory once and treat a race-created directory as success.
    if (P3P_MKDIR(pPath) == 0 || errno == EEXIST) {
        return 1;
    }

    snprintf(pReason, ReasonCapacity, "Failed to create output directory %s: %s", pPath, strerror(errno));
    return 0;
}

int P3PFileOps_ReadFile(const char* pPath,
                        unsigned char** ppData,
                        size_t* pSize,
                        char* pReason,
                        size_t ReasonCapacity) {
    FILE* pInputFile;
    P3PFileInfo Info;
    unsigned char* pBuffer;
    size_t BytesRead;

    // Initialize outputs immediately so cleanup stays simple for every caller.
    if (ppData == NULL || pSize == NULL) {
        snprintf(pReason, ReasonCapacity, "Invalid output buffer for file read.");
        return 0;
    }

    *ppData = NULL;
    *pSize = 0;

    // Validate that the path points to a regular file before opening it.
    if (!P3PFileOps_QueryPath(pPath, &Info) || !Info.Exists || Info.IsDirectory) {
        snprintf(pReason, ReasonCapacity, "Input file does not exist or is not a file: %s", pPath);
        return 0;
    }

    pInputFile = fopen(pPath, "rb");
    if (pInputFile == NULL) {
        snprintf(pReason, ReasonCapacity, "Failed to open input %s: %s", pPath, strerror(errno));
        return 0;
    }

    // Read the whole file into memory because save files here are small and fixed-size.
    pBuffer = NULL;
    if (Info.Size > 0) {
        pBuffer = (unsigned char*) malloc(Info.Size);
        if (pBuffer == NULL) {
            fclose(pInputFile);
            snprintf(pReason, ReasonCapacity, "Out of memory while reading %s", pPath);
            return 0;
        }
    }

    BytesRead = Info.Size > 0 ? fread(pBuffer, 1, Info.Size, pInputFile) : 0;
    fclose(pInputFile);

    // Reject short reads so converters never operate on partial save data.
    if (BytesRead != Info.Size) {
        free(pBuffer);
        snprintf(pReason, ReasonCapacity, "Failed while reading %s", pPath);
        return 0;
    }

    *ppData = pBuffer;
    *pSize = Info.Size;
    return 1;
}

int P3PFileOps_WriteFile(const char* pPath,
                         const unsigned char* pData,
                         size_t Size,
                         int Overwrite,
                         char* pReason,
                         size_t ReasonCapacity) {
    FILE* pOutputFile;
    P3PFileInfo Info;

    // Refuse to clobber an existing file unless the caller asked for that explicitly.
    if (!P3PFileOps_QueryPath(pPath, &Info)) {
        snprintf(pReason, ReasonCapacity, "Failed to inspect output path: %s", pPath);
        return 0;
    }

    if (!Overwrite && Info.Exists) {
        snprintf(pReason, ReasonCapacity, "Refusing to overwrite existing file: %s", pPath);
        return 0;
    }

    // Write the file in one shot and remove it again if any write fails.
    pOutputFile = fopen(pPath, "wb");
    if (pOutputFile == NULL) {
        snprintf(pReason, ReasonCapacity, "Failed to open output %s: %s", pPath, strerror(errno));
        return 0;
    }

    if (Size > 0 && fwrite(pData, 1, Size, pOutputFile) != Size) {
        fclose(pOutputFile);
        remove(pPath);
        snprintf(pReason, ReasonCapacity, "Failed while writing %s", pPath);
        return 0;
    }

    fclose(pOutputFile);
    return 1;
}

int P3PFileOps_CopyFile(const char* pInputPath,
                        const char* pOutputPath,
                        int Overwrite,
                        size_t* pCopiedSize,
                        char* pReason,
                        size_t ReasonCapacity) {
    unsigned char* pData;
    size_t Size;

    // Reuse the shared read/write helpers so copy behavior stays consistent.
    if (!P3PFileOps_ReadFile(pInputPath, &pData, &Size, pReason, ReasonCapacity)) {
        return 0;
    }

    if (!P3PFileOps_WriteFile(pOutputPath, pData, Size, Overwrite, pReason, ReasonCapacity)) {
        free(pData);
        return 0;
    }

    // Return the copied size for summary reporting when the caller wants it.
    free(pData);
    if (pCopiedSize != NULL) {
        *pCopiedSize = Size;
    }

    return 1;
}
