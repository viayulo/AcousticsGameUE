// Copyright (c) 2022 Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.
#include "AcousticsComputePoolConfigurationPanel.h"
#include "SAcousticsEdit.h"
#include "AcousticsSharedState.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Modules/ModuleManager.h"
#include "IStructureDetailsView.h"
#include "ComputePoolConfigurationDetailsCustomization.h"

#define LOCTEXT_NAMESPACE "SAcousticsComputePoolConfigurationPanel"

TMap<FVirtualMachineSize, FString> g_VirtualMachineSizeMap;

void SAcousticsComputePoolConfigurationPanel::Construct(const FArguments& InArgs)
{
    // Initialize VM size map
    g_VirtualMachineSizeMap.Empty();
    g_VirtualMachineSizeMap.Add(FVirtualMachineSize::Standard_F8s_v2, TEXT("Standard_F8s_v2"));
    g_VirtualMachineSizeMap.Add(FVirtualMachineSize::Standard_F16s_v2, TEXT("Standard_F16s_v2"));
    g_VirtualMachineSizeMap.Add(FVirtualMachineSize::Standard_H8, TEXT("Standard_H8"));
    g_VirtualMachineSizeMap.Add(FVirtualMachineSize::Standard_H16, TEXT("Standard_H16"));

    // Initialize settings view
    FDetailsViewArgs detailsViewArgs;
    detailsViewArgs.bUpdatesFromSelection = false;
    detailsViewArgs.bLockable = false;
    detailsViewArgs.bAllowSearch = false;
    detailsViewArgs.NameAreaSettings = FDetailsViewArgs::HideNameArea;
    // Disable unused vertical scrollbar
    detailsViewArgs.bShowScrollBar = false;

    FStructureDetailsViewArgs structureViewArgs;
    structureViewArgs.bShowObjects = true;
    structureViewArgs.bShowAssets = true;
    structureViewArgs.bShowClasses = true;
    structureViewArgs.bShowInterfaces = true;

    m_Pool.Initialize();

    // Register the detail customization class for the compute pool config panel.
    auto& propertyModule = FModuleManager::GetModuleChecked<FPropertyEditorModule>("PropertyEditor");
    m_DetailsView = propertyModule.CreateStructureDetailView(detailsViewArgs, structureViewArgs, nullptr);
    m_DetailsView->GetDetailsView()->RegisterInstancedCustomPropertyTypeLayout(
        "ComputePoolConfig",
        FOnGetPropertyTypeCustomizationInstance::CreateStatic(
            &FComputePoolConfigurationDetailsCustomization::MakeInstance));

    m_DetailsView->SetStructureData(MakeShareable(
        new FStructOnScope(FComputePoolConfigurationDetails::StaticStruct(), reinterpret_cast<uint8*>(&m_Pool))));
    m_DetailsView->GetOnFinishedChangingPropertiesDelegate().AddLambda(
        [this](const FPropertyChangedEvent&) { m_Pool.UpdateConfiguration(); });

    // clang-format off
    ChildSlot
    [
        SNew(SScrollBox)
        .Orientation(EOrientation::Orient_Horizontal)
        + SScrollBox::Slot()
        [
            SNew(SBox)
            .MinDesiredWidth(500)
            [
                m_DetailsView->GetWidget()->AsShared()
            ]
        ]
    ];
    // clang-format on
}

void FComputePoolConfigurationDetails::Initialize()
{
    const auto& preconfiguredPool = AcousticsSharedState::GetComputePoolConfiguration();
    for (uint8 i = 0; i < 4; ++i)
    {
        auto key = static_cast<FVirtualMachineSize>(i);
        auto size = g_VirtualMachineSizeMap[key];
        if (size == preconfiguredPool.vm_size)
        {
            m_Pool.m_VirtualMachine = key;
            break;
        }
    }

    m_Pool.m_Nodes = preconfiguredPool.nodes;
    m_Pool.m_UseLowPriNodes = preconfiguredPool.use_low_priority_nodes;
    UpdateCostEstimate();
}

void FComputePoolConfigurationDetails::UpdateConfiguration()
{
    // Restrict the nodes to probe count
    auto config = AcousticsSharedState::GetSimulationConfiguration();
    if (config != nullptr && config->IsReady())
    {
        m_Pool.m_Nodes = FMath::Min(config->GetProbeCount(), m_Pool.m_Nodes);
    }

    // Setup the Python bridge to the CloudProcessor
    FComputePoolConfiguration pool;
    pool.vm_size = g_VirtualMachineSizeMap[m_Pool.m_VirtualMachine];
    pool.nodes = m_Pool.m_Nodes;
    pool.use_low_priority_nodes = m_Pool.m_UseLowPriNodes;
    AcousticsSharedState::SetComputePoolConfiguration(pool);

    UpdateCostEstimate();
}

void FComputePoolConfigurationDetails::UpdateCostEstimate()
{
    auto duration = FTimespan::FromMinutes(AcousticsSharedState::EstimateProcessingTime());
    if (duration == FTimespan::Zero())
    {
        m_Pool.m_TimeEstimate = LOCTEXT("Unavailable", "Not Available");
        m_Pool.m_CostEstimate = m_Pool.m_TimeEstimate;
    }
    else
    {
        auto formatDuration = [](const FTimespan& time)
        {
            TArray<FText> parts;
            if (time.GetDays() > 0)
            {
                parts.Add(FText::Format(LOCTEXT("Days", "{0} {0}|plural(one=day,other=days)"), time.GetDays()));
            }
            if (time.GetHours() > 0)
            {
                parts.Add(FText::Format(LOCTEXT("Hours", "{0} {0}|plural(one=hour,other=hours)"), time.GetHours()));
            }
            if (time.GetMinutes() > 0 || parts.IsEmpty())
            {
                parts.Add(FText::Format(LOCTEXT("Minutes", "{0} {0}|plural(one=minute,other=minutes)"), time.GetMinutes()));
            }
            return FText::Join(INVTEXT(" "), parts);
        };
        m_Pool.m_TimeEstimate = formatDuration(duration);
        m_Pool.m_CostEstimate = formatDuration(m_Pool.m_Nodes * duration);
    }
}

#undef LOCTEXT_NAMESPACE