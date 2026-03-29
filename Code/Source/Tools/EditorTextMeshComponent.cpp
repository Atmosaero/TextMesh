/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include "EditorTextMeshComponent.h"

#include "../Common/TextMeshRenderProxy.h"
#include "TextMeshFontAssetPropertyHandler.h"

#include <AtomLyIntegration/CommonFeatures/Material/MaterialComponentBus.h>
#include <AtomLyIntegration/CommonFeatures/Material/MaterialComponentConstants.h>
#include <AzCore/Asset/AssetManagerBus.h>
#include <AzCore/Serialization/EditContext.h>
#include <AzCore/Serialization/SerializeContext.h>
#include <AzToolsFramework/API/EntityCompositionRequestBus.h>
#include <AzToolsFramework/API/ToolsApplicationAPI.h>
#include <AzToolsFramework/Component/EditorComponentAPIBus.h>

namespace TextMesh
{
    namespace
    {
        constexpr const char* DefaultFontPath = "@engroot@/Assets/Engine/Fonts/default.font";
        constexpr const char* TextMaterialSlotLabel = "Default Material";
        constexpr const char* EditorTextMeshFallbackMaterialPath = "materials/basic_grey.azmaterial";
        constexpr AZ::u32 TextMaterialSlotStableId = 1;

        AZ::Data::Asset<AZ::RPI::MaterialAsset> GetEditorTextMeshFallbackMaterialAsset()
        {
            static AZ::Data::Asset<AZ::RPI::MaterialAsset> fallbackMaterialAsset;
            if (!fallbackMaterialAsset.GetId().IsValid())
            {
                AZ::Data::AssetId materialAssetId;
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(
                    materialAssetId,
                    &AZ::Data::AssetCatalogRequestBus::Events::GetAssetIdByPath,
                    EditorTextMeshFallbackMaterialPath,
                    azrtti_typeid<AZ::RPI::MaterialAsset>(),
                    false);

                if (materialAssetId.IsValid())
                {
                    fallbackMaterialAsset =
                        AZ::Data::AssetManager::Instance().GetAsset<AZ::RPI::MaterialAsset>(materialAssetId, AZ::Data::AssetLoadBehavior::QueueLoad);
                }
            }
            else if (!fallbackMaterialAsset.IsReady())
            {
                fallbackMaterialAsset.QueueLoad();
            }

            return fallbackMaterialAsset;
        }
    } // namespace

    EditorTextMeshComponent::~EditorTextMeshComponent() = default;

    void EditorTextMeshComponent::Reflect(AZ::ReflectContext* context)
    {
        if (auto* serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            serializeContext->Class<EditorTextMeshComponent, AzToolsFramework::Components::EditorComponentBase>()
                ->Version(2, &EditorTextMeshComponent::VersionConverter)
                ->Field("FontPath", &EditorTextMeshComponent::m_fontPath)
                ->Field("Configuration", &EditorTextMeshComponent::m_configuration);

            if (AZ::EditContext* editContext = serializeContext->GetEditContext())
            {
                editContext->Class<EditorTextMeshComponent>("Text Mesh", "Generates extruded 3D text geometry from font outlines")
                    ->ClassElement(AZ::Edit::ClassElements::EditorData, "")
                    ->Attribute(AZ::Edit::Attributes::Category, "Graphics")
                    ->Attribute(AZ::Edit::Attributes::AppearsInAddComponentMenu, AZ_CRC_CE("Game"))
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, true)
                    ->UIElement(AZ::Edit::UIHandlers::Button, "", "Add a Material Component to edit material overrides")
                        ->Attribute(AZ::Edit::Attributes::ButtonText, "Add Material Component")
                        ->Attribute(AZ::Edit::Attributes::Visibility, &EditorTextMeshComponent::GetEditorMaterialComponentVisibility)
                        ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EditorTextMeshComponent::AddEditorMaterialComponent)
                    ->DataElement("TextMeshFontAsset", &EditorTextMeshComponent::m_fontPath, "Font", "LyShine .font asset that defines the source typeface")
                        ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EditorTextMeshComponent::OnConfigurationChanged)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EditorTextMeshComponent::m_configuration, "Configuration", "Text mesh generation settings")
                        ->Attribute(AZ::Edit::Attributes::Visibility, AZ::Edit::PropertyVisibility::ShowChildrenOnly)
                        ->Attribute(AZ::Edit::Attributes::AutoExpand, true)
                        ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EditorTextMeshComponent::OnConfigurationChanged);
            }
        }
    }

    bool EditorTextMeshComponent::VersionConverter(AZ::SerializeContext& context, AZ::SerializeContext::DataElementNode& classElement)
    {
        if (classElement.GetVersion() <= 1)
        {
            const int fontPathIndex = classElement.FindElement(AZ_CRC_CE("FontPath"));
            const int configurationIndex = classElement.FindElement(AZ_CRC_CE("Configuration"));
            if (configurationIndex >= 0)
            {
                AZStd::string fontPath;
                AZ::SerializeContext::DataElementNode& configurationElement = classElement.GetSubElement(configurationIndex);

                if (fontPathIndex >= 0)
                {
                    classElement.GetSubElement(fontPathIndex).GetData(fontPath);
                }

                const int configurationFontPathIndex = configurationElement.FindElement(AZ_CRC_CE("FontPath"));
                AZStd::string configurationFontPath;
                if (configurationFontPathIndex >= 0)
                {
                    configurationElement.GetSubElement(configurationFontPathIndex).GetData(configurationFontPath);
                }

                if (fontPath.empty())
                {
                    fontPath = configurationFontPath;
                }
                if (configurationFontPath.empty())
                {
                    configurationFontPath = fontPath;
                }

                if (!configurationFontPath.empty())
                {
                    if (configurationFontPathIndex >= 0)
                    {
                        configurationElement.GetSubElement(configurationFontPathIndex).SetData(context, configurationFontPath);
                    }
                    else
                    {
                        const int newFontPathIndex = configurationElement.AddElementWithData(context, "FontPath", configurationFontPath);
                        if (newFontPathIndex < 0)
                        {
                            return false;
                        }
                    }
                }

                if (fontPathIndex >= 0)
                {
                    classElement.GetSubElement(fontPathIndex).SetData(context, fontPath);
                }
                else if (!fontPath.empty())
                {
                    const int newFontPathIndex = classElement.AddElementWithData(context, "FontPath", fontPath);
                    if (newFontPathIndex < 0)
                    {
                        return false;
                    }
                }
            }
        }

        return true;
    }

    void EditorTextMeshComponent::GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided)
    {
        provided.push_back(AZ_CRC_CE("TextMeshRenderService"));
        provided.push_back(AZ_CRC_CE("MaterialConsumerService"));
    }

    void EditorTextMeshComponent::GetIncompatibleServices(AZ::ComponentDescriptor::DependencyArrayType& incompatible)
    {
        incompatible.push_back(AZ_CRC_CE("TextMeshRenderService"));
    }

    void EditorTextMeshComponent::GetRequiredServices(AZ::ComponentDescriptor::DependencyArrayType& required)
    {
        required.push_back(AZ_CRC_CE("TransformService"));
    }

    void EditorTextMeshComponent::GetDependentServices([[maybe_unused]] AZ::ComponentDescriptor::DependencyArrayType& dependent)
    {
    }

    void EditorTextMeshComponent::Activate()
    {
        AzToolsFramework::Components::EditorComponentBase::Activate();
        m_renderProxy = aznew TextMeshRenderProxy();
        SyncFontPathToConfiguration();
        m_renderProxy->Activate(GetEntityId(), m_configuration);
        AZ::Render::MaterialConsumerRequestBus::Handler::BusConnect(GetEntityId());
        AZ::Render::MaterialComponentNotificationBus::Handler::BusConnect(GetEntityId());
        AZ::TransformNotificationBus::Handler::BusConnect(GetEntityId());
        AZ::Render::MaterialConsumerNotificationBus::Event(
            GetEntityId(), &AZ::Render::MaterialConsumerNotifications::OnMaterialAssignmentSlotsChanged);
        RefreshPreview();
    }

    void EditorTextMeshComponent::Deactivate()
    {
        AZ::TickBus::Handler::BusDisconnect();
        AZ::Render::MaterialComponentNotificationBus::Handler::BusDisconnect();
        AZ::Render::MaterialConsumerRequestBus::Handler::BusDisconnect();
        AZ::TransformNotificationBus::Handler::BusDisconnect();
        if (m_renderProxy)
        {
            m_renderProxy->Deactivate();
            delete m_renderProxy;
            m_renderProxy = nullptr;
        }
        AzToolsFramework::Components::EditorComponentBase::Deactivate();
    }

    void EditorTextMeshComponent::BuildGameEntity(AZ::Entity* gameEntity)
    {
        if (!gameEntity)
        {
            return;
        }

        auto* runtimeComponent = gameEntity->CreateComponent<TextMeshComponent>();
        if (runtimeComponent)
        {
            SyncFontPathToConfiguration();
            runtimeComponent->SetConfiguration(m_configuration);
        }
    }

    void EditorTextMeshComponent::SyncFontPathToConfiguration()
    {
        const bool editorHasMeaningfulFont =
            !m_fontPath.empty() &&
            m_fontPath != DefaultFontPath;
        const bool configurationHasMeaningfulFont =
            !m_configuration.m_fontPath.empty() &&
            m_configuration.m_fontPath != DefaultFontPath;

        if (editorHasMeaningfulFont)
        {
            m_configuration.m_fontPath = m_fontPath;
        }
        else if (configurationHasMeaningfulFont)
        {
            m_fontPath = m_configuration.m_fontPath;
        }
        else
        {
            if (m_fontPath.empty())
            {
                m_fontPath = DefaultFontPath;
            }
            if (m_configuration.m_fontPath.empty())
            {
                m_configuration.m_fontPath = m_fontPath;
            }
        }
    }

    AZ::Crc32 EditorTextMeshComponent::AddEditorMaterialComponent()
    {
        if (HasEditorMaterialComponent() || m_addMaterialComponentQueued)
        {
            return AZ::Edit::PropertyRefreshLevels::None;
        }

        m_addMaterialComponentQueued = true;
        const AZ::EntityId entityId = GetEntityId();
        // Structural entity edits from a property button can confuse the live inspector/prefab dirty state
        // if they happen during the same ChangeNotify callback. Queue the composition change to the next
        // system tick so the property editor can finish its current update before the component list changes.
        AZ::SystemTickBus::QueueFunction([this, entityId]()
        {
            m_addMaterialComponentQueued = false;

            if (HasEditorMaterialComponent())
            {
                InvalidatePropertyDisplay(AzToolsFramework::Refresh_EntireTree);
                return;
            }

            AzToolsFramework::ScopedUndoBatch undoBatch("Add Material Component");
            AzToolsFramework::EntityCompositionRequests::AddComponentsOutcome addOutcome;
            AzToolsFramework::EntityCompositionRequestBus::BroadcastResult(
                addOutcome,
                &AzToolsFramework::EntityCompositionRequests::AddComponentsToEntities,
                AzToolsFramework::EntityIdList{ entityId },
                AZ::ComponentTypeList{ AZ::Render::EditorMaterialComponentTypeId });

            if (addOutcome.IsSuccess())
            {
                AzToolsFramework::ScopedUndoBatch::MarkEntityDirty(entityId);
                SetDirty();
                InvalidatePropertyDisplay(AzToolsFramework::Refresh_EntireTree);
            }
        });

        return AZ::Edit::PropertyRefreshLevels::None;
    }

    bool EditorTextMeshComponent::HasEditorMaterialComponent() const
    {
        bool hasComponent = false;
        AzToolsFramework::EditorComponentAPIBus::BroadcastResult(
            hasComponent,
            &AzToolsFramework::EditorComponentAPIRequests::HasComponentOfType,
            GetEntityId(),
            AZ::Render::EditorMaterialComponentTypeId);
        return hasComponent;
    }

    AZ::u32 EditorTextMeshComponent::GetEditorMaterialComponentVisibility() const
    {
        return HasEditorMaterialComponent() ? AZ::Edit::PropertyVisibility::Hide : AZ::Edit::PropertyVisibility::Show;
    }

    AZ::Render::MaterialAssignmentMap EditorTextMeshComponent::GetCurrentMaterialMap() const
    {
        AZ::Render::MaterialAssignmentMap materialMap;
        AZ::Render::MaterialComponentRequestBus::EventResult(
            materialMap, GetEntityId(), &AZ::Render::MaterialComponentRequests::GetMaterialMapCopy);

        if (!materialMap.empty())
        {
            return materialMap;
        }

        return GetDefaultMaterialMap();
    }

    void EditorTextMeshComponent::ApplyCurrentMaterials()
    {
        if (m_renderProxy)
        {
            m_renderProxy->ApplyMaterialAssignments(GetCurrentMaterialMap());
        }
    }

    AZ::u32 EditorTextMeshComponent::OnConfigurationChanged()
    {
        SyncFontPathToConfiguration();
        RefreshPreview();
        return AZ::Edit::PropertyRefreshLevels::EntireTree;
    }

    void EditorTextMeshComponent::OnTick([[maybe_unused]] float deltaTime, [[maybe_unused]] AZ::ScriptTimePoint time)
    {
        if (m_renderProxy)
        {
            SyncFontPathToConfiguration();
            m_renderProxy->SetConfiguration(m_configuration);
            m_renderProxy->Activate(GetEntityId(), m_configuration);
            const TextMeshRenderProxy::RefreshResult refreshResult = m_renderProxy->Refresh();
            if (refreshResult == TextMeshRenderProxy::RefreshResult::Success)
            {
                ApplyCurrentMaterials();
                AZ::TickBus::Handler::BusDisconnect();
            }
            else if (refreshResult != TextMeshRenderProxy::RefreshResult::RetryLater)
            {
                AZ::TickBus::Handler::BusDisconnect();
            }
        }
    }

    void EditorTextMeshComponent::OnTransformChanged(const AZ::Transform&, const AZ::Transform& world)
    {
        if (m_renderProxy)
        {
            m_renderProxy->OnTransformChanged(world);
        }
    }

    void EditorTextMeshComponent::RefreshPreview()
    {
        if (!m_renderProxy)
        {
            return;
        }

        SyncFontPathToConfiguration();
        m_renderProxy->SetConfiguration(m_configuration);
        m_renderProxy->Activate(GetEntityId(), m_configuration);
        const TextMeshRenderProxy::RefreshResult refreshResult = m_renderProxy->Refresh();
        if (refreshResult == TextMeshRenderProxy::RefreshResult::Success)
        {
            ApplyCurrentMaterials();
            if (AZ::TickBus::Handler::BusIsConnected())
            {
                AZ::TickBus::Handler::BusDisconnect();
            }
        }
        else if (refreshResult == TextMeshRenderProxy::RefreshResult::RetryLater)
        {
            if (!AZ::TickBus::Handler::BusIsConnected())
            {
                AZ::TickBus::Handler::BusConnect();
            }
        }
        else if (AZ::TickBus::Handler::BusIsConnected())
        {
            AZ::TickBus::Handler::BusDisconnect();
        }
    }

    AZ::Render::MaterialAssignmentId EditorTextMeshComponent::FindMaterialAssignmentId(
        AZ::Render::MaterialAssignmentLodIndex lod, const AZStd::string& label) const
    {
        const bool lodMatches = lod == AZ::Render::MaterialAssignmentId::NonLodIndex;
        if (!lodMatches)
        {
            return AZ::Render::MaterialAssignmentId{};
        }

        if (label.empty())
        {
            return AZ::Render::DefaultMaterialAssignmentId;
        }

        return AZStd::string::npos != AZStd::string(TextMaterialSlotLabel).find(label)
            ? AZ::Render::MaterialAssignmentId::CreateFromStableIdOnly(TextMaterialSlotStableId)
            : AZ::Render::MaterialAssignmentId{};
    }

    AZ::Render::MaterialAssignmentLabelMap EditorTextMeshComponent::GetMaterialLabels() const
    {
        return {
            { AZ::Render::DefaultMaterialAssignmentId, TextMaterialSlotLabel },
            { AZ::Render::MaterialAssignmentId::CreateFromStableIdOnly(TextMaterialSlotStableId), TextMaterialSlotLabel }
        };
    }

    AZ::Render::MaterialAssignmentMap EditorTextMeshComponent::GetDefaultMaterialMap() const
    {
        AZ::Render::MaterialAssignmentMap materialMap;
        AZ::Data::Asset<AZ::RPI::MaterialAsset> materialAsset = m_configuration.m_materialAsset;
        if (!materialAsset.GetId().IsValid())
        {
            materialAsset = GetEditorTextMeshFallbackMaterialAsset();
        }

        if (materialAsset.GetId().IsValid())
        {
            materialMap[AZ::Render::DefaultMaterialAssignmentId] = AZ::Render::MaterialAssignment(materialAsset);
            materialMap[AZ::Render::MaterialAssignmentId::CreateFromStableIdOnly(TextMaterialSlotStableId)] =
                AZ::Render::MaterialAssignment(materialAsset);
        }
        return materialMap;
    }

    AZStd::unordered_set<AZ::Name> EditorTextMeshComponent::GetModelUvNames() const
    {
        return {};
    }

    void EditorTextMeshComponent::OnMaterialsEdited()
    {
        ApplyCurrentMaterials();
    }

    void EditorTextMeshComponent::OnMaterialsUpdated([[maybe_unused]] const AZ::Render::MaterialAssignmentMap& materials)
    {
        ApplyCurrentMaterials();
    }

    void EditorTextMeshComponent::OnMaterialPropertiesUpdated([[maybe_unused]] const AZ::Render::MaterialAssignmentMap& materials)
    {
        ApplyCurrentMaterials();
    }
} // namespace TextMesh
