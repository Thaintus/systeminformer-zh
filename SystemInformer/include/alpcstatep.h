/* Captured ALPC state descriptors, no driver operations. */
#ifndef _PH_ALPC_STATEP_H
#define _PH_ALPC_STATEP_H
static CONST PH_ACCESS_ENTRY AlpcStateFlags[] =
{
    { L"Initialized", 0x0001UL, FALSE, FALSE, L"Initialized" },
    { L"ConnectionPending", 0x0008UL, FALSE, FALSE, L"Connection pending" },
    { L"ConnectionRefused", 0x0010UL, FALSE, FALSE, L"Connection refused" },
    { L"Disconnected", 0x0020UL, FALSE, FALSE, L"Disconnected" },
    { L"Closed", 0x0040UL, FALSE, FALSE, L"Closed" },
    { L"NoFlushOnClose", 0x0080UL, FALSE, FALSE, L"No flush on close" },
    { L"ReturnExtendedInfo", 0x0100UL, FALSE, FALSE, L"Return extended info" },
    { L"Waitable", 0x0200UL, FALSE, FALSE, L"Waitable" },
    { L"DynamicSecurity", 0x0400UL, FALSE, FALSE, L"Dynamic security" },
    { L"Wow64CompletionList", 0x0800UL, FALSE, FALSE, L"WOW64 completion list" },
    { L"Lpc", 0x1000UL, FALSE, FALSE, L"LPC" },
    { L"LpcToLpc", 0x2000UL, FALSE, FALSE, L"LPC-to-LPC" },
    { L"HasCompletionList", 0x4000UL, FALSE, FALSE, L"Has completion list" },
    { L"HadCompletionList", 0x8000UL, FALSE, FALSE, L"Had completion list" },
    { L"EnableCompletionList", 0x10000UL, FALSE, FALSE, L"Enable completion list" },
};
C_ASSERT(RTL_NUMBER_OF(AlpcStateFlags) == 15);
#endif
