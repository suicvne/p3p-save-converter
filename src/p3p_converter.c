#include "p3p_converter.h"

#include "p3p_file_ops.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char RootPath[P3P_PATH_CAPACITY];
    char PayloadPath[P3P_PATH_CAPACITY];
    char ExtraPath[P3P_PATH_CAPACITY];
    int IsDirectory;
} P3PPSPInput;

static void P3PConverter_SetReason(char* pReason, size_t ReasonCapacity, const char* pMessage) {
    if (pReason != NULL && ReasonCapacity > 0) {
        snprintf(pReason, ReasonCapacity, "%s", pMessage);
    }
}

static int P3PConverter_ResolvePSPInput(const char* pInputPath,
                                        P3PPSPInput* pInput,
                                        char* pReason,
                                        size_t ReasonCapacity) {
    P3PFileInfo Info;
    char EncryptedPath[P3P_PATH_CAPACITY];
    char DecryptedPath[P3P_PATH_CAPACITY];
    char ExtraPath[P3P_PATH_CAPACITY];

    // Confirm the incoming path exists before trying to classify it.
    if (!P3PFileOps_QueryPath(pInputPath, &Info) || !Info.Exists) {
        snprintf(pReason, ReasonCapacity, "Input path does not exist: %s", pInputPath);
        return 0;
    }

    // Start from a clean structure so optional fields are easy to test later.
    memset(pInput, 0, sizeof(*pInput));
    snprintf(pInput->RootPath, sizeof(pInput->RootPath), "%s", pInputPath);

    if (Info.IsDirectory) {
        pInput->IsDirectory = 1;

        // Build the known PSP companion paths inside the save directory.
        if (!P3PFileOps_PathJoin(EncryptedPath, sizeof(EncryptedPath), pInputPath, P3P_PSP_MAIN_FILENAME) ||
            !P3PFileOps_PathJoin(DecryptedPath, sizeof(DecryptedPath), pInputPath, P3P_PSP_DECRYPTED_FILENAME) ||
            !P3PFileOps_PathJoin(ExtraPath, sizeof(ExtraPath), pInputPath, P3P_PSP_PC_EXTRA_FILENAME)) {
            P3PConverter_SetReason(pReason, ReasonCapacity, "Input path is too long.");
            return 0;
        }

        // Prefer the decrypted payload, but allow a direct payload-sized main file too.
        if (P3PFileOps_QueryPath(DecryptedPath, &Info) && Info.Exists && !Info.IsDirectory) {
            snprintf(pInput->PayloadPath, sizeof(pInput->PayloadPath), "%s", DecryptedPath);
        } else if (P3PFileOps_QueryPath(EncryptedPath, &Info) && Info.Exists && !Info.IsDirectory &&
                   Info.Size == P3P_PSP_PAYLOAD_SIZE) {
            snprintf(pInput->PayloadPath, sizeof(pInput->PayloadPath), "%s", EncryptedPath);
        } else if (P3PFileOps_QueryPath(EncryptedPath, &Info) && Info.Exists && !Info.IsDirectory) {
            snprintf(pReason,
                     ReasonCapacity,
                     "Found %s but no decrypted payload. Real raw PSP decryption still needs the Persona 3 Portable save key.",
                     EncryptedPath);
            return 0;
        } else {
            snprintf(pReason,
                     ReasonCapacity,
                     "Directory input is missing %s and %s: %s",
                     P3P_PSP_MAIN_FILENAME,
                     P3P_PSP_DECRYPTED_FILENAME,
                     pInputPath);
            return 0;
        }

        // Capture the preserved PC-only tail if this PSP folder already has one.
        if (P3PFileOps_QueryPath(ExtraPath, &Info) && Info.Exists && !Info.IsDirectory) {
            snprintf(pInput->ExtraPath, sizeof(pInput->ExtraPath), "%s", ExtraPath);
        }

        return 1;
    }

    // Direct file inputs must already be payload-sized unless they are the decrypt companion.
    if (!P3PFileOps_BasenameEquals(pInputPath, P3P_PSP_DECRYPTED_FILENAME)) {
        if (Info.Size != P3P_PSP_PAYLOAD_SIZE) {
            snprintf(pReason,
                     ReasonCapacity,
                     "Direct PSP payload inputs must be %u-byte decrypted payloads. Raw encrypted PSP saves are not supported yet.",
                     (unsigned) P3P_PSP_PAYLOAD_SIZE);
            return 0;
        }
    }

    snprintf(pInput->PayloadPath, sizeof(pInput->PayloadPath), "%s", pInputPath);
    return 1;
}

static int P3PConverter_ResolvePCExtraDefaults(unsigned char* pPCExtra,
                                               size_t PCExtraSize,
                                               char* pReason,
                                               size_t ReasonCapacity) {
    // Default the PC-only region to zeroes when PSP data has no preserved sidecar.
    if (pPCExtra == NULL || PCExtraSize != P3P_PC_EXTRA_SIZE) {
        P3PConverter_SetReason(pReason, ReasonCapacity, "Invalid PC extra buffer.");
        return 0;
    }

    memset(pPCExtra, 0, PCExtraSize);
    return 1;
}

static int P3PConverter_LoadPSPPayloadAndExtra(const char* pInputPath,
                                               unsigned char** ppPayload,
                                               size_t* pPayloadSize,
                                               unsigned char* pPCExtra,
                                               P3PExtraSource* pExtraSource,
                                               char pResolvedInputPath[P3P_PATH_CAPACITY],
                                               char* pReason,
                                               size_t ReasonCapacity) {
    P3PPSPInput Input;
    unsigned char* pExtraData;
    size_t ExtraSize;

    // Resolve the PSP source into a payload path and optional preserved tail path.
    if (!P3PConverter_ResolvePSPInput(pInputPath, &Input, pReason, ReasonCapacity)) {
        return 0;
    }

    if (!P3PFileOps_ReadFile(Input.PayloadPath, ppPayload, pPayloadSize, pReason, ReasonCapacity)) {
        return 0;
    }

    // Enforce the expected payload size before any conversion proceeds.
    if (*pPayloadSize != P3P_PSP_PAYLOAD_SIZE) {
        free(*ppPayload);
        *ppPayload = NULL;
        snprintf(pReason,
                 ReasonCapacity,
                 "Expected a %u-byte PSP payload but found %zu bytes in %s",
                 (unsigned) P3P_PSP_PAYLOAD_SIZE,
                 *pPayloadSize,
                 Input.PayloadPath);
        return 0;
    }

    snprintf(pResolvedInputPath, P3P_PATH_CAPACITY, "%s", Input.PayloadPath);

    // If no sidecar exists, synthesize the PC-only tail with conservative defaults.
    if (Input.ExtraPath[0] == '\0') {
        if (!P3PConverter_ResolvePCExtraDefaults(pPCExtra, P3P_PC_EXTRA_SIZE, pReason, ReasonCapacity)) {
            free(*ppPayload);
            *ppPayload = NULL;
            return 0;
        }

        *pExtraSource = P3P_EXTRA_SOURCE_DEFAULTS;
        return 1;
    }

    // Otherwise load the preserved tail and validate its exact size.
    if (!P3PFileOps_ReadFile(Input.ExtraPath, &pExtraData, &ExtraSize, pReason, ReasonCapacity)) {
        free(*ppPayload);
        *ppPayload = NULL;
        return 0;
    }

    if (ExtraSize != P3P_PC_EXTRA_SIZE) {
        free(pExtraData);
        free(*ppPayload);
        *ppPayload = NULL;
        snprintf(pReason,
                 ReasonCapacity,
                 "Expected %u bytes in %s but found %zu bytes.",
                 (unsigned) P3P_PC_EXTRA_SIZE,
                 Input.ExtraPath,
                 ExtraSize);
        return 0;
    }

    memcpy(pPCExtra, pExtraData, ExtraSize);
    free(pExtraData);
    *pExtraSource = P3P_EXTRA_SOURCE_PSP_SIDECAR;
    return 1;
}

static int P3PConverter_LoadPCSave(const char* pInputPath,
                                   unsigned char** ppPayload,
                                   size_t* pPayloadSize,
                                   unsigned char* pPCExtra,
                                   char pResolvedInputPath[P3P_PATH_CAPACITY],
                                   char* pReason,
                                   size_t ReasonCapacity) {
    unsigned char* pData;
    size_t DataSize;

    // Load the full PC save so we can split it into payload and PC-only tail sections.
    if (!P3PFileOps_ReadFile(pInputPath, &pData, &DataSize, pReason, ReasonCapacity)) {
        return 0;
    }

    if (DataSize != P3P_PC_BIN_SIZE) {
        free(pData);
        snprintf(pReason,
                 ReasonCapacity,
                 "Expected a %u-byte PC save but found %zu bytes in %s",
                 (unsigned) P3P_PC_BIN_SIZE,
                 DataSize,
                 pInputPath);
        return 0;
    }

    // Copy out the PSP-sized payload into its own buffer for later writing.
    *ppPayload = (unsigned char*) malloc(P3P_PSP_PAYLOAD_SIZE);
    if (*ppPayload == NULL) {
        free(pData);
        snprintf(pReason, ReasonCapacity, "Out of memory while converting %s", pInputPath);
        return 0;
    }

    memcpy(*ppPayload, pData, P3P_PSP_PAYLOAD_SIZE);
    memcpy(pPCExtra, pData + P3P_PSP_PAYLOAD_SIZE, P3P_PC_EXTRA_SIZE);
    free(pData);

    *pPayloadSize = P3P_PSP_PAYLOAD_SIZE;
    snprintf(pResolvedInputPath, P3P_PATH_CAPACITY, "%s", pInputPath);
    return 1;
}

static P3PDirection P3PConverter_DetectDirection(const char* pInputPath) {
    P3PFileInfo Info;

    // Try to infer the requested conversion from the source kind and size.
    if (!P3PFileOps_QueryPath(pInputPath, &Info) || !Info.Exists) {
        return P3P_DIRECTION_AUTO;
    }

    if (Info.IsDirectory) {
        return P3P_DIRECTION_PSP_TO_PC;
    }

    if (P3PFileOps_BasenameEquals(pInputPath, P3P_PSP_DECRYPTED_FILENAME) ||
        P3PFileOps_BasenameEquals(pInputPath, P3P_PSP_MAIN_FILENAME)) {
        return P3P_DIRECTION_PSP_TO_PC;
    }

    if (Info.Size == P3P_PC_BIN_SIZE) {
        return P3P_DIRECTION_PC_TO_PSP;
    }

    if (Info.Size == P3P_PSP_PAYLOAD_SIZE) {
        return P3P_DIRECTION_PSP_TO_PC;
    }

    return P3P_DIRECTION_AUTO;
}

static int P3PConverter_ConvertPSPToPC(const char* pInputPath,
                                       const char* pOutputDir,
                                       int Slot,
                                       int Overwrite,
                                       const char* pTemplateBinslotPath,
                                       P3PConversionResult* pResult,
                                       char* pReason,
                                       size_t ReasonCapacity) {
    unsigned char* pPayload;
    unsigned char OutputData[P3P_PC_BIN_SIZE];
    unsigned char PCExtra[P3P_PC_EXTRA_SIZE];
    size_t PayloadSize;
    char OutputName[32];
    char OutputBinslotName[36];
    size_t CopiedSize;

    // Load the PSP payload and whichever PC-only tail data is available.
    pPayload = NULL;
    if (!P3PConverter_LoadPSPPayloadAndExtra(pInputPath,
                                             &pPayload,
                                             &PayloadSize,
                                             PCExtra,
                                             &pResult->ExtraSource,
                                             pResult->ResolvedInputPath,
                                             pReason,
                                             ReasonCapacity)) {
        return 0;
    }

    // Rebuild the PC save by appending the PC-only region after the PSP payload.
    memcpy(OutputData, pPayload, P3P_PSP_PAYLOAD_SIZE);
    memcpy(OutputData + P3P_PSP_PAYLOAD_SIZE, PCExtra, P3P_PC_EXTRA_SIZE);
    free(pPayload);

    snprintf(OutputName, sizeof(OutputName), "P3PSAVE%04d.BIN", Slot);
    if (!P3PFileOps_PathJoin(pResult->OutputMainPath, sizeof(pResult->OutputMainPath), pOutputDir, OutputName)) {
        P3PConverter_SetReason(pReason, ReasonCapacity, "Output path is too long.");
        return 0;
    }

    if (!P3PFileOps_WriteFile(pResult->OutputMainPath,
                              OutputData,
                              sizeof(OutputData),
                              Overwrite,
                              pReason,
                              ReasonCapacity)) {
        return 0;
    }

    // Store summary details before optionally handling the sidecar template copy.
    pResult->PayloadSize = PayloadSize;
    pResult->PCExtraSize = P3P_PC_EXTRA_SIZE;

    if (pTemplateBinslotPath != NULL) {
        snprintf(OutputBinslotName, sizeof(OutputBinslotName), "P3PSAVE%04d.BINslot", Slot);
        if (!P3PFileOps_PathJoin(pResult->OutputAuxPath,
                                 sizeof(pResult->OutputAuxPath),
                                 pOutputDir,
                                 OutputBinslotName)) {
            remove(pResult->OutputMainPath);
            P3PConverter_SetReason(pReason, ReasonCapacity, "Output BINslot path is too long.");
            return 0;
        }

        // Copy the caller-provided PC sidecar so the slot pair is ready to use.
        if (!P3PFileOps_CopyFile(pTemplateBinslotPath,
                                 pResult->OutputAuxPath,
                                 Overwrite,
                                 &CopiedSize,
                                 pReason,
                                 ReasonCapacity)) {
            remove(pResult->OutputMainPath);
            return 0;
        }

        snprintf(pResult->TemplateBinslotPath,
                 sizeof(pResult->TemplateBinslotPath),
                 "%s",
                 pTemplateBinslotPath);
        pResult->UsedTemplateBinslot = 1;
    }

    return 1;
}

static int P3PConverter_ConvertPCToPSP(const char* pInputPath,
                                       const char* pOutputDir,
                                       int Overwrite,
                                       P3PConversionResult* pResult,
                                       char* pReason,
                                       size_t ReasonCapacity) {
    unsigned char* pPayload;
    unsigned char PCExtra[P3P_PC_EXTRA_SIZE];
    size_t PayloadSize;

    // Split the PC save into its PSP payload and preserved PC-only tail.
    pPayload = NULL;
    if (!P3PConverter_LoadPCSave(pInputPath,
                                 &pPayload,
                                 &PayloadSize,
                                 PCExtra,
                                 pResult->ResolvedInputPath,
                                 pReason,
                                 ReasonCapacity)) {
        return 0;
    }

    if (!P3PFileOps_PathJoin(pResult->OutputMainPath,
                             sizeof(pResult->OutputMainPath),
                             pOutputDir,
                             P3P_PSP_DECRYPTED_FILENAME) ||
        !P3PFileOps_PathJoin(pResult->OutputAuxPath,
                             sizeof(pResult->OutputAuxPath),
                             pOutputDir,
                             P3P_PSP_PC_EXTRA_FILENAME)) {
        free(pPayload);
        P3PConverter_SetReason(pReason, ReasonCapacity, "Output path is too long.");
        return 0;
    }

    // Write both artifacts so a later PSP -> PC pass can restore the full PC save.
    if (!P3PFileOps_WriteFile(pResult->OutputMainPath,
                              pPayload,
                              PayloadSize,
                              Overwrite,
                              pReason,
                              ReasonCapacity) ||
        !P3PFileOps_WriteFile(pResult->OutputAuxPath,
                              PCExtra,
                              sizeof(PCExtra),
                              Overwrite,
                              pReason,
                              ReasonCapacity)) {
        free(pPayload);
        remove(pResult->OutputMainPath);
        remove(pResult->OutputAuxPath);
        return 0;
    }

    free(pPayload);
    pResult->PayloadSize = PayloadSize;
    pResult->PCExtraSize = P3P_PC_EXTRA_SIZE;
    pResult->ExtraSource = P3P_EXTRA_SOURCE_PC_BIN;
    return 1;
}

int P3PConverter_ConvertSave(const char* pInputPath,
                             const char* pOutputDir,
                             P3PDirection Direction,
                             int Slot,
                             int Overwrite,
                             const char* pTemplateBinslotPath,
                             P3PConversionResult* pResult,
                             char* pReason,
                             size_t ReasonCapacity) {
    // Validate the shared output pointers before any work begins.
    if (pResult == NULL || pReason == NULL || ReasonCapacity == 0) {
        return 0;
    }

    memset(pResult, 0, sizeof(*pResult));
    pReason[0] = '\0';

    // Reject obviously invalid arguments with a direct error string.
    if (pInputPath == NULL || pOutputDir == NULL) {
        P3PConverter_SetReason(pReason, ReasonCapacity, "Input and output paths are required.");
        return 0;
    }

    if (Slot < 1 || Slot > 10) {
        P3PConverter_SetReason(pReason, ReasonCapacity, "Slot must be between 1 and 10.");
        return 0;
    }

    // Infer the direction when the caller did not force one explicitly.
    if (Direction == P3P_DIRECTION_AUTO) {
        Direction = P3PConverter_DetectDirection(pInputPath);
        if (Direction == P3P_DIRECTION_AUTO) {
            P3PConverter_SetReason(pReason, ReasonCapacity, "Could not determine conversion direction from the input.");
            return 0;
        }
    }

    if (!P3PFileOps_EnsureDirectoryExists(pOutputDir, pReason, ReasonCapacity)) {
        return 0;
    }

    // Record the high-level request and then dispatch to the matching converter.
    pResult->Direction = Direction;
    snprintf(pResult->InputPath, sizeof(pResult->InputPath), "%s", pInputPath);

    if (Direction == P3P_DIRECTION_PSP_TO_PC) {
        return P3PConverter_ConvertPSPToPC(pInputPath,
                                           pOutputDir,
                                           Slot,
                                           Overwrite,
                                           pTemplateBinslotPath,
                                           pResult,
                                           pReason,
                                           ReasonCapacity);
    }

    return P3PConverter_ConvertPCToPSP(pInputPath, pOutputDir, Overwrite, pResult, pReason, ReasonCapacity);
}

int P3PConverter_ParseDirection(const char* pValue, P3PDirection* pDirection) {
    // Accept the CLI spellings directly so parsing stays simple and explicit.
    if (pValue == NULL || pDirection == NULL) {
        return 0;
    }

    if (strcmp(pValue, "auto") == 0) {
        *pDirection = P3P_DIRECTION_AUTO;
        return 1;
    }

    if (strcmp(pValue, "psp-to-pc") == 0) {
        *pDirection = P3P_DIRECTION_PSP_TO_PC;
        return 1;
    }

    if (strcmp(pValue, "pc-to-psp") == 0) {
        *pDirection = P3P_DIRECTION_PC_TO_PSP;
        return 1;
    }

    return 0;
}

const char* P3PConverter_DirectionLabel(P3PDirection Direction) {
    // Convert the enum to the same labels the CLI exposes.
    switch (Direction) {
        case P3P_DIRECTION_PSP_TO_PC:
            return "psp-to-pc";
        case P3P_DIRECTION_PC_TO_PSP:
            return "pc-to-psp";
        default:
            return "auto";
    }
}

static const char* P3PConverter_ExtraSourceLabel(P3PExtraSource ExtraSource) {
    // Summarize how the PC-only tail was populated for the user-facing report.
    switch (ExtraSource) {
        case P3P_EXTRA_SOURCE_DEFAULTS:
            return "defaulted to zero-filled PC-only data";
        case P3P_EXTRA_SOURCE_PSP_SIDECAR:
            return "restored from PSP sidecar";
        case P3P_EXTRA_SOURCE_PC_BIN:
            return "copied from the PC save tail";
        default:
            return "not used";
    }
}

void P3PConverter_PrintSummary(const P3PConversionResult* pResult) {
    // Skip printing when callers pass a null summary pointer.
    if (pResult == NULL) {
        return;
    }

    printf("Direction   : %s\n", P3PConverter_DirectionLabel(pResult->Direction));
    printf("Input       : %s\n", pResult->ResolvedInputPath[0] != '\0' ? pResult->ResolvedInputPath : pResult->InputPath);
    printf("Output main : %s\n", pResult->OutputMainPath);
    printf("Payload     : %zu bytes\n", pResult->PayloadSize);
    printf("PC extra    : %zu bytes (%s)\n", pResult->PCExtraSize, P3PConverter_ExtraSourceLabel(pResult->ExtraSource));

    // Include optional output paths only when this run actually produced them.
    if (pResult->OutputAuxPath[0] != '\0') {
        printf("Output aux  : %s\n", pResult->OutputAuxPath);
    }

    if (pResult->UsedTemplateBinslot) {
        printf("BINslot tpl : %s\n", pResult->TemplateBinslotPath);
    }

    // End with a brief reminder of how this conversion used the preserved tail.
    printf("\n");
    if (pResult->Direction == P3P_DIRECTION_PC_TO_PSP) {
        printf("PC -> PSP writes the decrypted payload plus %s so a future PSP -> PC conversion can\n",
               P3P_PSP_PC_EXTRA_FILENAME);
        printf("restore the PC-only tail instead of dropping it.\n");
    } else {
        printf("PSP -> PC rebuilds the %u-byte PC save from the %u-byte PSP payload and the preserved\n",
               (unsigned) P3P_PC_BIN_SIZE,
               (unsigned) P3P_PSP_PAYLOAD_SIZE);
        printf("or defaulted %u-byte PC-only tail.\n", (unsigned) P3P_PC_EXTRA_SIZE);
    }
}
