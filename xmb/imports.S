/* GPL-3.0-or-later. Adapted from GCLite imports.S, see NOTICE.txt. */
    .set noreorder
#include "pspstub.s"
    STUB_START "SystemCtrlForUser",0x40090000,0x00030005
    STUB_FUNC 0x1C90BECB,sctrlHENSetStartModuleHandler
    STUB_FUNC 0xABA7F1B0,sctrlKernelLoadExecVSHMs2
    STUB_FUNC 0x159AF5CC,sctrlHENFindFunction
    STUB_END
    STUB_START "KUBridge",0x40090000,0x00010005
    STUB_FUNC 0x24331850,kuKernelGetModel
    STUB_END
