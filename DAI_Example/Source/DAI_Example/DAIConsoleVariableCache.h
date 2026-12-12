#pragma once

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ScopeRWLock.h"

/** Indexed handles; unregister waits for active reads before releasing an object. */
class FDAIConsoleVariableCache
{
public:
    explicit FDAIConsoleVariableCache(TConstArrayView<const TCHAR*> InNames) : Names(InNames)
    {
        Variables.SetNumZeroed(Names.Num());
        UnregisteredHandle = IConsoleManager::Get().OnConsoleObjectUnregistered().AddRaw(
            this, &FDAIConsoleVariableCache::OnUnregistered);
    }

    ~FDAIConsoleVariableCache() { Shutdown(); }

    void Shutdown()
    {
        if (UnregisteredHandle.IsValid())
        {
            IConsoleManager::Get().OnConsoleObjectUnregistered().Remove(UnregisteredHandle);
            UnregisteredHandle.Reset();
        }
    }

    template<typename T> T Read(int32 Index) const
    {
        if (!Names.IsValidIndex(Index)) return T{};
        for (;;)
        {
            uint64 ObservedRevision;
            {
                FReadScopeLock Guard(Lock);
                if (IConsoleVariable* Variable = Variables[Index]) return Value<T>(*Variable);
                ObservedRevision = Revision;
            }

            // Never acquire the registry lock while holding our lock: unregister
            // broadcasts its invalidation callback while holding the registry lock.
            IConsoleVariable* Resolved = IConsoleManager::Get().FindConsoleVariable(Names[Index]);
            FWriteScopeLock Guard(Lock);
#if WITH_DEV_AUTOMATION_TESTS
            ++RegistryLookupCount;
#endif
            if (ObservedRevision != Revision) continue;
            Variables[Index] = Resolved;
            // Do not cache missing variables: Blueprint-owned CVars can register later.
            return Resolved ? Value<T>(*Resolved) : T{};
        }
    }

#if WITH_DEV_AUTOMATION_TESTS
    uint64 GetRegistryLookupCount() const
    {
        FReadScopeLock Guard(Lock);
        return RegistryLookupCount;
    }
#endif

private:
    template<typename T> static T Value(const IConsoleVariable& Variable)
    {
        if constexpr (std::is_same_v<T, float>) return Variable.GetFloat();
        else return static_cast<T>(Variable.GetInt());
    }

    void OnUnregistered(const TCHAR* Name, IConsoleObject* Object)
    {
        FWriteScopeLock Guard(Lock);
        // Also invalidates in-flight misses before the console manager frees Object.
        ++Revision;
        for (IConsoleVariable*& Variable : Variables) Variable = nullptr;
    }

    TConstArrayView<const TCHAR*> Names;
    mutable FRWLock Lock;
    mutable TArray<IConsoleVariable*> Variables;
    uint64 Revision = 0;
    FDelegateHandle UnregisteredHandle;
#if WITH_DEV_AUTOMATION_TESTS
    mutable uint64 RegistryLookupCount = 0;
#endif
};
