#include "p3p_converter.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void PrintUsage(FILE* pStream, const char* pProgramName) {
    fprintf(pStream,
            "Usage: %s --input <save-file-or-dir> --output-dir <dir> [--direction <mode>]\n"
            "          [--slot <n>] [--template-binslot <pc-binslot>] [--overwrite]\n"
            "\n"
            "Directions:\n"
            "  auto       Infer direction from the input path and file size.\n"
            "  psp-to-pc  Build a PC .BIN from a PSP decrypted payload or save directory.\n"
            "  pc-to-psp  Split a PC .BIN into a PSP decrypted payload plus a PC-extra sidecar.\n"
            "\n"
            "PSP inputs:\n"
            "  - A PSP/PPSSPP save directory containing %s\n"
            "  - A PSP/PPSSPP save directory containing %s\n"
            "  - A direct path to a %u-byte decrypted PSP payload\n"
            "\n"
            "Notes:\n"
            "  - Raw encrypted PSP %s decryption is not implemented yet.\n"
            "  - PC -> PSP stores the PC-only tail in %s so round-trips can preserve it.\n"
            "  - --template-binslot only applies to psp-to-pc output.\n",
            pProgramName,
            P3P_PSP_MAIN_FILENAME,
            P3P_PSP_DECRYPTED_FILENAME,
            (unsigned) P3P_PSP_PAYLOAD_SIZE,
            P3P_PSP_MAIN_FILENAME,
            P3P_PSP_PC_EXTRA_FILENAME);
}

int main(int ArgCount, char** ArgValues) {
    const char* pInputPath = NULL;
    const char* pOutputDir = NULL;
    const char* pTemplateBinslotPath = NULL;
    P3PDirection Direction = P3P_DIRECTION_AUTO;
    int Slot = 1;
    int Overwrite = 0;
    int Index;
    char Reason[P3P_REASON_CAPACITY];
    P3PConversionResult Result;

    // Walk the command line once and capture the requested conversion settings.
    for (Index = 1; Index < ArgCount; ++Index) {
        if (strcmp(ArgValues[Index], "--input") == 0 && Index + 1 < ArgCount) {
            pInputPath = ArgValues[++Index];
        } else if (strcmp(ArgValues[Index], "--output-dir") == 0 && Index + 1 < ArgCount) {
            pOutputDir = ArgValues[++Index];
        } else if (strcmp(ArgValues[Index], "--template-binslot") == 0 && Index + 1 < ArgCount) {
            pTemplateBinslotPath = ArgValues[++Index];
        } else if (strcmp(ArgValues[Index], "--direction") == 0 && Index + 1 < ArgCount) {
            if (!P3PConverter_ParseDirection(ArgValues[++Index], &Direction)) {
                fprintf(stderr, "Unknown direction: %s\n\n", ArgValues[Index]);
                PrintUsage(stderr, ArgValues[0]);
                return 1;
            }
        } else if (strcmp(ArgValues[Index], "--slot") == 0 && Index + 1 < ArgCount) {
            Slot = atoi(ArgValues[++Index]);
        } else if (strcmp(ArgValues[Index], "--overwrite") == 0) {
            Overwrite = 1;
        } else if (strcmp(ArgValues[Index], "--help") == 0 || strcmp(ArgValues[Index], "-h") == 0) {
            PrintUsage(stdout, ArgValues[0]);
            return 0;
        } else {
            fprintf(stderr, "Unknown or incomplete argument: %s\n\n", ArgValues[Index]);
            PrintUsage(stderr, ArgValues[0]);
            return 1;
        }
    }

    // Reject incomplete invocations before we touch the converter logic.
    if (pInputPath == NULL || pOutputDir == NULL) {
        PrintUsage(stderr, ArgValues[0]);
        return 1;
    }

    // Run the conversion and report the detailed reason on failure.
    if (!P3PConverter_ConvertSave(pInputPath,
                                  pOutputDir,
                                  Direction,
                                  Slot,
                                  Overwrite,
                                  pTemplateBinslotPath,
                                  &Result,
                                  Reason,
                                  sizeof(Reason))) {
        fprintf(stderr, "Conversion failed: %s\n", Reason);
        return 1;
    }

    // Print the resulting file paths and save-layout details for the caller.
    P3PConverter_PrintSummary(&Result);
    return 0;
}
