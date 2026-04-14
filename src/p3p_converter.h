#ifndef P3P_CONVERTER_H
#define P3P_CONVERTER_H

#include <stddef.h>

#define P3P_PATH_CAPACITY 4096
#define P3P_REASON_CAPACITY 256

#define P3P_PSP_PAYLOAD_SIZE 88500u
#define P3P_PC_BIN_SIZE 91932u
#define P3P_PC_EXTRA_SIZE (P3P_PC_BIN_SIZE - P3P_PSP_PAYLOAD_SIZE)

#define P3P_PSP_MAIN_FILENAME "P3PSAVE.BIN"
#define P3P_PSP_DECRYPTED_FILENAME "P3PSAVE.BIN (decrypt).dat"
#define P3P_PSP_PC_EXTRA_FILENAME "P3PSAVE.PCEXT"

typedef enum {
    P3P_DIRECTION_AUTO = 0,
    P3P_DIRECTION_PSP_TO_PC = 1,
    P3P_DIRECTION_PC_TO_PSP = 2
} P3PDirection;

typedef enum {
    P3P_EXTRA_SOURCE_NONE = 0,
    P3P_EXTRA_SOURCE_DEFAULTS = 1,
    P3P_EXTRA_SOURCE_PSP_SIDECAR = 2,
    P3P_EXTRA_SOURCE_PC_BIN = 3
} P3PExtraSource;

typedef struct {
    P3PDirection Direction;
    P3PExtraSource ExtraSource;
    char InputPath[P3P_PATH_CAPACITY];
    char ResolvedInputPath[P3P_PATH_CAPACITY];
    char OutputMainPath[P3P_PATH_CAPACITY];
    char OutputAuxPath[P3P_PATH_CAPACITY];
    char TemplateBinslotPath[P3P_PATH_CAPACITY];
    size_t PayloadSize;
    size_t PCExtraSize;
    int UsedTemplateBinslot;
} P3PConversionResult;

int P3PConverter_ConvertSave(const char* pInputPath,
                             const char* pOutputDir,
                             P3PDirection Direction,
                             int Slot,
                             int Overwrite,
                             const char* pTemplateBinslotPath,
                             P3PConversionResult* pResult,
                             char* pReason,
                             size_t ReasonCapacity);

int P3PConverter_ParseDirection(const char* pValue, P3PDirection* pDirection);
const char* P3PConverter_DirectionLabel(P3PDirection Direction);
void P3PConverter_PrintSummary(const P3PConversionResult* pResult);

#endif
