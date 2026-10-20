/* Private worker/presentation contract. Test callbacks never execute system commands. */
#ifndef _PH_MEMORY_LIST_COMMANDP_H
#define _PH_MEMORY_LIST_COMMANDP_H

typedef VOID NTAPI PH_MEMORY_LIST_COMMAND_CALLBACK(HWND ParentWindow, PPH_STRING *Message);
typedef PH_MEMORY_LIST_COMMAND_CALLBACK *PPH_MEMORY_LIST_COMMAND_CALLBACK;
typedef struct _PH_MEMORY_LIST_COMMAND_ENTRY
{
    PPH_MEMORY_LIST_COMMAND_CALLBACK Callback;
    PH_STRINGREF WorkingMessage;
} PH_MEMORY_LIST_COMMAND_ENTRY, *PPH_MEMORY_LIST_COMMAND_ENTRY;

typedef struct _PH_MEMORY_LIST_COMMAND_CONTEXT
{
    HWND WindowHandle;
    HANDLE ThreadHandle;
    volatile LONG Cancel;
    BOOLEAN Completed;
    PH_QUEUED_LOCK MessageLock;
    PPH_STRING Message;
    volatile LONG CommandsComplete;
    ULONG CommandsCount;
    PH_MEMORY_LIST_COMMAND_ENTRY Commands[9];
} PH_MEMORY_LIST_COMMAND_CONTEXT, *PPH_MEMORY_LIST_COMMAND_CONTEXT;

FORCEINLINE NTSTATUS PhpRunMemoryListCommands(PPH_MEMORY_LIST_COMMAND_CONTEXT Context)
{
    static const PH_STRINGREF lineBreak = PH_STRINGREF_INIT(L"\r\n");
    PPH_MEMORY_LIST_COMMAND_CONTEXT context = Context;
    assert(context->CommandsCount <= RTL_NUMBER_OF(context->Commands));

    for (ULONG i = 0; i < context->CommandsCount; i++)
    {
        PPH_MEMORY_LIST_COMMAND_ENTRY entry;
        PPH_STRING message = NULL;

        entry = &context->Commands[i];

        if (InterlockedCompareExchange(&context->Cancel, 0, 0))
            break;

        PH_STRINGREF workingMessage = PhLocalizeStringRef(&entry->WorkingMessage);
        PhAcquireQueuedLockExclusive(&context->MessageLock);
        if (context->Message)
            PhMoveReference(&context->Message, PhConcatStringRef3(&context->Message->sr, &lineBreak, &workingMessage));
        else
            context->Message = PhCreateString2(&workingMessage);
        PhReleaseQueuedLockExclusive(&context->MessageLock);

        entry->Callback(context->WindowHandle, &message);

        // Publish the result and completed count together. Otherwise the UI
        // can observe completion with the previous message and stop polling.
        PhAcquireQueuedLockExclusive(&context->MessageLock);
        if (message)
            PhMoveReference(&context->Message, PhConcatStringRef3(&context->Message->sr, &lineBreak, &message->sr));
        InterlockedIncrement(&context->CommandsComplete);
        PhReleaseQueuedLockExclusive(&context->MessageLock);
        PhClearReference(&message);
    }

    return STATUS_SUCCESS;
}
FORCEINLINE PPH_STRING PhpReferenceMemoryListCommandMessage(
    PPH_MEMORY_LIST_COMMAND_CONTEXT Context, PULONG CommandsComplete)
{
    PPH_STRING message;
    PhAcquireQueuedLockExclusive(&Context->MessageLock);
    message = Context->Message ? PhReferenceObject(Context->Message) : NULL;
    *CommandsComplete = (ULONG)InterlockedCompareExchange(&Context->CommandsComplete, 0, 0);
    PhReleaseQueuedLockExclusive(&Context->MessageLock);
    return message;
}

#endif
