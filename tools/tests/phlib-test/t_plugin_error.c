/* Captured production error formatting and one-time-message wrapper.
 * No plugin image, dialog, driver or real setting is touched. */
#include "tests.h"
#include <guisup.h>
#include <settings.h>
#include "../../../SystemInformer/include/phsettings.h"

static ULONG PhpPluginWarningEnabled;
static ULONG PhpPluginWarningWrites;
static ULONG PhpPluginDialogCalls;
static BOOLEAN PhpPluginDialogSuccess;
static BOOLEAN PhpPluginCheckbox;
static PPH_STRING PhpPluginTitle;
static PPH_STRING PhpPluginBody;
static PPH_STRING PhpPluginVerification;

static ULONG PhpPluginGetSetting(PCWSTR Name)
{
    assert(wcscmp(Name, SETTING_ENABLE_WARNINGS) == 0);
    return PhpPluginWarningEnabled;
}

static VOID PhpPluginSetSetting(PCWSTR Name, ULONG Value)
{
    assert(wcscmp(Name, SETTING_ENABLE_WARNINGS) == 0 && Value == FALSE);
    PhpPluginWarningWrites++;
    PhpPluginWarningEnabled = Value;
}

static BOOLEAN PhpPluginCaptureDialog(
    PTASKDIALOGCONFIG Config, PULONG Button, PULONG Radio, PBOOLEAN Checked)
{
    PhpPluginDialogCalls++;
    assert(Config->hwndParent == NULL);
    assert(Config->dwCommonButtons == TDCBF_CLOSE_BUTTON);
    assert(Config->pszMainIcon == TD_ERROR_ICON);
    assert(Config->dwFlags & TDF_ALLOW_DIALOG_CANCELLATION);
    // Copy what the actual wrapper passed, without translating it in the sink.
    PhMoveReference(&PhpPluginTitle, PhCreateString(Config->pszMainInstruction));
    PhMoveReference(&PhpPluginBody, PhCreateString(Config->pszContent));
    PhMoveReference(&PhpPluginVerification, PhCreateString(Config->pszVerificationText));
    if (!PhpPluginDialogSuccess)
        return FALSE;
    if (Button) *Button = IDCLOSE;
    if (Radio) *Radio = 0;
    if (Checked) *Checked = PhpPluginCheckbox;
    return TRUE;
}

// Rename only endpoints/settings and local test symbols. Generated fragments
// are byte-for-byte extracted production declarations, checked by Python.
#define PhGetIntegerSetting PhpPluginGetSetting
#define PhSetIntegerSetting PhpPluginSetSetting
#define PhShowTaskDialog PhpPluginCaptureDialog
#define PhShowMessageTaskDialogButtonFlagMappings PhpPluginButtonMappings
#define PhpShowMessageOneTime PhpPluginOneTimeV
#define PhShowMessageOneTime PhpPluginOneTime
#define PhpShowPluginErrorMessage PhpPluginProductionErrorMessage
#include "plugin_error_fixture.generated.h"
#undef PhpShowPluginErrorMessage
#undef PhShowMessageOneTime
#undef PhpShowMessageOneTime
#undef PhShowMessageTaskDialogButtonFlagMappings
#undef PhShowTaskDialog
#undef PhSetIntegerSetting
#undef PhGetIntegerSetting

static VOID PhpPluginResetCapture(ULONG Enabled, BOOLEAN Success, BOOLEAN Checkbox)
{
    PhClearReference(&PhpPluginTitle);
    PhClearReference(&PhpPluginBody);
    PhClearReference(&PhpPluginVerification);
    PhpPluginWarningEnabled = Enabled;
    PhpPluginWarningWrites = 0;
    PhpPluginDialogCalls = 0;
    PhpPluginDialogSuccess = Success;
    PhpPluginCheckbox = Checkbox;
}

VOID Test_plugin_error(VOID)
{
    ULONG language = PhGetCurrentLanguage();
    PHP_PLUGIN_LOAD_ERROR errors[4] = { 0 };
    PPH_LIST list = PhCreateList(4);
    PPH_STRING osText = PhGetStatusMessage(STATUS_DLL_NOT_FOUND, 0);
    PPH_STRING raw;
    PPH_STRING rawSaved;
    PH_STRING_BUILDER expected;
    WCHAR longName[4096];

    assert(osText != NULL);
    raw = PhConcatStrings2(osText->Buffer, L" [literal %s %lx, \x539f\x6587]");
    rawSaved = PhCreateString2(&raw->sr);
    errors[0].FileName = PhCreateString(L"C:\\not-loaded\\Original.dll");
    errors[0].ErrorMessage = raw;
    errors[0].Status = STATUS_DLL_NOT_FOUND;
    errors[1].FileName = PhCreateString(L"C:\\not-loaded\\\x63d2\x4ef6.dll");
    errors[1].Status = (NTSTATUS)0xe012d123;
    errors[2].FileName = PhCreateString(L"C:\\not-loaded\\Lookalike.dll");
    errors[2].ErrorMessage = PhCreateString(L"An unknown error occurred.");
    errors[2].Status = STATUS_ACCESS_DENIED;
    errors[3].FileName = PhCreateString(L"C:\\not-loaded\\Empty.dll");
    errors[3].ErrorMessage = PhCreateString(L"");
    errors[3].Status = STATUS_UNSUCCESSFUL;
    for (ULONG i = 0; i < RTL_NUMBER_OF(errors); i++)
        PhAddItemList(list, &errors[i]);

    for (ULONG cn = 0; cn < 2; cn++)
    {
        PhInitializeLocalization(cn ? PH_LANGUAGE_CHINESE_SIMPLIFIED : PH_LANGUAGE_ENGLISH);
        PhInitializeStringBuilder(&expected, 512);
        PhAppendStringBuilder2(&expected, L"Original.dll: ");
        PhAppendStringBuilder(&expected, &raw->sr);
        PhAppendStringBuilder2(&expected, L" (0xc0000135)\n\n\x63d2\x4ef6.dll: ");
        PhAppendStringBuilder2(&expected, cn ? L"\x53d1\x751f\x672a\x77e5\x9519\x8bef\x3002" : L"An unknown error occurred.");
        PhAppendStringBuilder2(&expected, L" (0xe012d123)\n\nLookalike.dll: An unknown error occurred. (0xc0000022)\n\nEmpty.dll:  (0xc0000001)");

        for (ULONG mode = 0; mode < 4; mode++)
        {
            PhpPluginResetCapture(mode != 3, mode != 2, mode == 1);
            PhpPluginProductionErrorMessage(list);
            assert(list->Count == 4);
            if (mode == 3)
            {
                assert(PhpPluginDialogCalls == 0 && PhpPluginWarningWrites == 0);
                continue;
            }
            assert(PhpPluginDialogCalls == 1);
            assert(PhEqualString2(PhpPluginTitle, cn ? L"\x65e0\x6cd5\x52a0\x8f7d\x4ee5\x4e0b\x63d2\x4ef6" : L"Unable to load the following plugin(s)", FALSE));
            assert(PhEqualString(PhpPluginBody, expected.String, FALSE));
            assert(PhEqualString2(PhpPluginVerification, PhLocalizeString(L"Don't show this message again"), FALSE));
            assert(PhpPluginWarningWrites == (mode == 1 ? 1UL : 0UL));
            assert(PhEqualString2(errors[0].FileName, L"C:\\not-loaded\\Original.dll", FALSE));
            assert(PhEqualString(errors[0].ErrorMessage, rawSaved, FALSE));
            assert(PhEqualString2(errors[2].ErrorMessage, L"An unknown error occurred.", FALSE));
            assert(errors[0].Status == STATUS_DLL_NOT_FOUND && errors[1].Status == (NTSTATUS)0xe012d123);
        }
        PhDeleteStringBuilder(&expected);
    }

    // Long synthetic data exercises builder growth without touching the filesystem.
    for (ULONG i = 0; i < RTL_NUMBER_OF(longName) - 1; i++) longName[i] = L'W';
    longName[RTL_NUMBER_OF(longName) - 1] = UNICODE_NULL;
    PhMoveReference(&errors[0].ErrorMessage, PhCreateString(longName));
    PhInitializeLocalization(PH_LANGUAGE_CHINESE_SIMPLIFIED);
    PhpPluginResetCapture(TRUE, TRUE, FALSE);
    PhpPluginProductionErrorMessage(list);
    assert(PhFindStringInString(PhpPluginBody, 0, longName) != SIZE_MAX);
    assert(PhpPluginBody->Length > 4096 * sizeof(WCHAR));
    assert(PhpPluginWarningWrites == 0);

    PhpPluginResetCapture(FALSE, FALSE, FALSE);
    for (ULONG i = 0; i < RTL_NUMBER_OF(errors); i++)
    {
        PhDereferenceObject(errors[i].FileName);
        PhClearReference(&errors[i].ErrorMessage);
    }
    PhDereferenceObject(osText);
    PhDereferenceObject(rawSaved);
    PhDereferenceObject(list);
    PhInitializeLocalization(language);
    puts("Plugin errors: production formatter/wrapper captured; EN/CN title/fallback, raw OS text/DLL/status, NULL/empty, long data and mock warning branches passed. No plugin load, UI or real settings call.");
}
