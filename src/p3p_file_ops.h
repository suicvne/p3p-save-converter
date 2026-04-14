#ifndef P3P_FILE_OPS_H
#define P3P_FILE_OPS_H

#include <stddef.h>

typedef struct P3PFileInfo {
    int Exists;
    int IsDirectory;
    size_t Size;
} P3PFileInfo;

int P3PFileOps_PathJoin(char* pBuffer, size_t Capacity, const char* pLeft, const char* pRight);
int P3PFileOps_BasenameEquals(const char* pPath, const char* pName);
int P3PFileOps_QueryPath(const char* pPath, P3PFileInfo* pInfo);
int P3PFileOps_EnsureDirectoryExists(const char* pPath, char* pReason, size_t ReasonCapacity);
int P3PFileOps_ReadFile(const char* pPath,
                        unsigned char** ppData,
                        size_t* pSize,
                        char* pReason,
                        size_t ReasonCapacity);
int P3PFileOps_WriteFile(const char* pPath,
                         const unsigned char* pData,
                         size_t Size,
                         int Overwrite,
                         char* pReason,
                         size_t ReasonCapacity);
int P3PFileOps_CopyFile(const char* pInputPath,
                        const char* pOutputPath,
                        int Overwrite,
                        size_t* pCopiedSize,
                        char* pReason,
                        size_t ReasonCapacity);

#endif
