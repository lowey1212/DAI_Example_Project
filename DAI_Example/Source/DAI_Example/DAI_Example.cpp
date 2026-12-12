// Fill out your copyright notice in the Description page of Project Settings.

#include "DAI_Example.h"
#include "DAIConsoleVariableLibrary.h"
#include "Modules/ModuleManager.h"

#include "Animation/AnimTypes.h"
#include "HAL/IConsoleManager.h"

#if !ENABLE_ANIM_DEBUG
namespace
{
// UE omits this debug CVar in Shipping/Test, but the Offset Root Bone node
// still runs. ABP_SandboxCharacter_Mover reads the CVar to select its root
// transform; a missing CVar returns false and incorrectly selects the capsule
// transform. Mirror the node's enabled default without adding animation ticks.
TAutoConsoleVariable<int32> CVarDAIShippingOffsetRootBoneEnabled(
    TEXT("a.AnimNode.OffsetRootBone.Enable"), 1,
    TEXT("Offset Root Bone state for DAI animation Blueprint queries when animation debugging is compiled out."));
}
#endif

class FDAIExampleModule : public FDefaultGameModuleImpl
{
public:
    virtual void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        UDAIConsoleVariableLibrary::InitializeCache();
    }
    virtual void ShutdownModule() override
    {
        UDAIConsoleVariableLibrary::ShutdownCache();
        FDefaultGameModuleImpl::ShutdownModule();
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FDAIExampleModule, DAI_Example, "DAI_Example");
