; Рабочие буферы NC. Привязка структуры к адресу после vars не излучает байты.
    STRUCT NC_BUFFERS
ncCatalogBases         BLOCK NC_CATALOG_SLOTS*2
ncCatalogs             BLOCK NC_CATALOG_SLOTS*8
ncCatalogTotals        BLOCK NC_CATALOG_SLOTS*2
ncParentName           BLOCK 13
ncViewHistoryA         BLOCK 1+MAX_PATH/2
ncViewHistoryB         BLOCK 1+MAX_PATH/2
ncOverwriteName        BLOCK 16
ncProgressLastPath     BLOCK 61
ncProgressDenom        BLOCK 4
ncProgressNumer        BLOCK 4
ncProgressNumber       BLOCK 4
ncProgressRemainder    BLOCK 4
ncCharText             BLOCK 2
ncTextBuffer           BLOCK 97
ncDecimalText          BLOCK 6
ncStatusHeader         BLOCK IMAGE_HEADER_SIZE
pipFontText            BLOCK 28
pipGeometry            BLOCK DISK_INFO.clusterBytes+2-DISK_INFO.volumeLabel
ncStateIO              BLOCK FILE_PATH_IO
flHandle               BLOCK FILE_HANDLE
    ENDS

ncBuffers NC_BUFFERS = vars+NC_VARIABLES
ncBuffersEnd = ncBuffers+NC_BUFFERS

    IF NC_FILE_COLORS && NC_BITMAP_SCROLL
ncColorCopyRequest = ncBuffersEnd
ncColorBuffersEnd = ncColorCopyRequest+10
    ELSE
ncColorBuffersEnd = ncBuffersEnd
    ENDIF

    IF NC_BANKED
    STRUCT NC_BANK_BUFFERS
pipFontName            BLOCK 8
ncBankDiskInfoBuffer   BLOCK 64
ncBankEpoch            BLOCK 32
ncBankNewEpoch         BLOCK 32
ncGfxRegisters         BLOCK MX_REGS
ncGfxResult            BLOCK GFX_RESULT_BYTES
ncEditorRegs           BLOCK MX_REGS
ncQRegisters           BLOCK MX_REGS
ncQTransfer            BLOCK MEM_COPY_REQUEST
ncQColorRect           BLOCK 26
ncBankSnapshot         BLOCK RESIDENT_STATE_BYTES
    ENDS
ncBankBuffers NC_BANK_BUFFERS = ncColorBuffersEnd
varsEnd = ncBankBuffers+NC_BANK_BUFFERS
    ELSE
uiHelpIndex = ncColorBuffersEnd
uiHelpRow   = uiHelpIndex+UI_HELP_INDEX_BYTES
varsEnd     = uiHelpRow+UI_HELP_COLUMNS
    ENDIF

ncCatalogBases         = ncBuffers.ncCatalogBases
ncCatalogs             = ncBuffers.ncCatalogs
ncCatalogTotals        = ncBuffers.ncCatalogTotals
ncParentName           = ncBuffers.ncParentName
ncOverwriteName        = ncBuffers.ncOverwriteName
ncProgressLastPath     = ncBuffers.ncProgressLastPath
ncProgressDenom        = ncBuffers.ncProgressDenom
ncProgressNumer        = ncBuffers.ncProgressNumer
ncProgressNumber       = ncBuffers.ncProgressNumber
ncProgressRemainder    = ncBuffers.ncProgressRemainder
ncCharText             = ncBuffers.ncCharText
ncTextBuffer           = ncBuffers.ncTextBuffer
ncDecimalText          = ncBuffers.ncDecimalText
ncStatusHeader         = ncBuffers.ncStatusHeader
pipFontText            = ncBuffers.pipFontText
pipGeometry            = ncBuffers.pipGeometry
ncStateIO              = ncBuffers.ncStateIO
flHandle               = ncBuffers.flHandle
    IF NC_BANKED
pipFontName            = ncBankBuffers.pipFontName
ncBankDiskInfoBuffer   = ncBankBuffers.ncBankDiskInfoBuffer
ncBankEpoch            = ncBankBuffers.ncBankEpoch
ncBankNewEpoch         = ncBankBuffers.ncBankNewEpoch
ncGfxRegisters         = ncBankBuffers.ncGfxRegisters
ncGfxResult            = ncBankBuffers.ncGfxResult
ncEditorRegs           = ncBankBuffers.ncEditorRegs
ncQRegisters           = ncBankBuffers.ncQRegisters
ncQTransfer            = ncBankBuffers.ncQTransfer
ncQColorRect           = ncBankBuffers.ncQColorRect
ncBankSnapshot         = ncBankBuffers.ncBankSnapshot
    ENDIF
pipGeometryEnd         = pipGeometry+DISK_INFO.clusterBytes+2-DISK_INFO.volumeLabel
