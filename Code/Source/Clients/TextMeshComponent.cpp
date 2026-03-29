/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <TextMesh/TextMeshComponent.h>

#include "../Common/TextMeshRenderProxy.h"
#include "TextMeshBuilder.h"

#include <AtomLyIntegration/CommonFeatures/Material/MaterialAssignment.h>
#include <AtomLyIntegration/CommonFeatures/Material/MaterialComponentBus.h>
#include <AzCore/Asset/AssetSerializer.h>
#include <AzCore/Asset/AssetManagerBus.h>
#include <AzCore/Debug/Trace.h>
#include <AzCore/Serialization/EditContext.h>
#include <AzCore/Serialization/SerializeContext.h>

namespace TextMesh
{
    namespace
    {
        constexpr const char* TextMaterialSlotLabel = "Default Material";
        constexpr const char* TextMeshComponentFallbackMaterialPath = "materials/basic_grey.azmaterial";
        constexpr AZ::u32 TextMaterialSlotStableId = 1;

        AZ::Data::Asset<AZ::RPI::MaterialAsset> GetTextMeshComponentFallbackMaterialAsset()
        {
            static AZ::Data::Asset<AZ::RPI::MaterialAsset> fallbackMaterialAsset;
            if (!fallbackMaterialAsset.GetId().IsValid())
            {
                AZ::Data::AssetId materialAssetId;
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(
                    materialAssetId,
                    &AZ::Data::AssetCatalogRequestBus::Events::GetAssetIdByPath,
                    TextMeshComponentFallbackMaterialPath,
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

    TextMeshComponent::TextMeshComponent(const TextMeshConfiguration& configuration)
        : m_configuration(configuration)
    {
    }

    TextMeshComponent::~TextMeshComponent() = default;

    void TextMeshConfiguration::Reflect(AZ::ReflectContext* context)
    {
        if (auto* serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            serializeContext->Enum<HorizontalAlignment>()
                ->Value("Left", HorizontalAlignment::Left)
                ->Value("Center", HorizontalAlignment::Center)
                ->Value("Right", HorizontalAlignment::Right);

            serializeContext->Class<TextMeshConfiguration, AZ::ComponentConfig>()
                ->Version(0)
                ->Field("Text", &TextMeshConfiguration::m_text)
                ->Field("FontPath", &TextMeshConfiguration::m_fontPath)
                ->Field("MaterialAsset", &TextMeshConfiguration::m_materialAsset)
                ->Field("FontPixelHeight", &TextMeshConfiguration::m_fontPixelHeight)
                ->Field("Depth", &TextMeshConfiguration::m_depth)
                ->Field("CurveTolerance", &TextMeshConfiguration::m_curveTolerance)
                ->Field("LineSpacingMultiplier", &TextMeshConfiguration::m_lineSpacingMultiplier)
                ->Field("LetterSpacing", &TextMeshConfiguration::m_letterSpacing)
                ->Field("Alignment", &TextMeshConfiguration::m_alignment)
                ->Field("CenterPivot", &TextMeshConfiguration::m_centerPivot);

            if (AZ::EditContext* editContext = serializeContext->GetEditContext())
            {
                editContext->Class<TextMeshConfiguration>("Text Mesh Config", "Configuration for procedural 3D text")
                    ->ClassElement(AZ::Edit::ClassElements::EditorData, "")
                    ->Attribute(AZ::Edit::Attributes::Visibility, AZ::Edit::PropertyVisibility::ShowChildrenOnly)
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, true)
                    ->DataElement(AZ::Edit::UIHandlers::MultiLineEdit, &TextMeshConfiguration::m_text, "Text", "UTF-8 text to extrude")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &TextMeshConfiguration::m_fontPixelHeight, "Font pixel height", "Glyph size used to evaluate outlines")
                        ->Attribute(AZ::Edit::Attributes::Min, 1.0f)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &TextMeshConfiguration::m_depth, "Depth", "Extrusion depth in local units")
                        ->Attribute(AZ::Edit::Attributes::Min, 0.01f)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &TextMeshConfiguration::m_curveTolerance, "Curve tolerance", "Lower values increase mesh density for curved glyphs")
                        ->Attribute(AZ::Edit::Attributes::Min, 0.01f)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &TextMeshConfiguration::m_lineSpacingMultiplier, "Line spacing", "Multiplier applied to font line height")
                        ->Attribute(AZ::Edit::Attributes::Min, 0.01f)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &TextMeshConfiguration::m_letterSpacing, "Letter spacing", "Additional horizontal spacing between glyphs")
                    ->DataElement(AZ::Edit::UIHandlers::ComboBox, &TextMeshConfiguration::m_alignment, "Alignment", "Horizontal layout alignment")
                        ->EnumAttribute(HorizontalAlignment::Left, "Left")
                        ->EnumAttribute(HorizontalAlignment::Center, "Center")
                        ->EnumAttribute(HorizontalAlignment::Right, "Right")
                    ->DataElement(AZ::Edit::UIHandlers::CheckBox, &TextMeshConfiguration::m_centerPivot, "Center pivot", "Recenters generated geometry around its local bounds");
            }
        }
    }

    void TextMeshComponent::Reflect(AZ::ReflectContext* context)
    {
        TextMeshConfiguration::Reflect(context);

        if (auto* serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            serializeContext->Class<TextMeshComponent, AZ::Component>()
                ->Version(0)
                ->Field("Configuration", &TextMeshComponent::m_configuration);
        }
    }

    void TextMeshComponent::GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided)
    {
        provided.push_back(AZ_CRC_CE("TextMeshRenderService"));
        provided.push_back(AZ_CRC_CE("MaterialConsumerService"));
    }

    void TextMeshComponent::GetIncompatibleServices(AZ::ComponentDescriptor::DependencyArrayType& incompatible)
    {
        incompatible.push_back(AZ_CRC_CE("TextMeshRenderService"));
    }

    void TextMeshComponent::GetRequiredServices(AZ::ComponentDescriptor::DependencyArrayType& required)
    {
        required.push_back(AZ_CRC_CE("TransformService"));
    }

    void TextMeshComponent::GetDependentServices([[maybe_unused]] AZ::ComponentDescriptor::DependencyArrayType& dependent)
    {
    }

    void TextMeshComponent::SetConfiguration(const TextMeshConfiguration& configuration)
    {
        m_configuration = configuration;
    }

    const TextMeshConfiguration& TextMeshComponent::GetConfiguration() const
    {
        return m_configuration;
    }

    bool TextMeshComponent::ReadInConfig(const AZ::ComponentConfig* baseConfig)
    {
        if (const auto* config = azrtti_cast<const TextMeshConfiguration*>(baseConfig))
        {
            m_configuration = *config;
            return true;
        }
        return false;
    }

    bool TextMeshComponent::WriteOutConfig(AZ::ComponentConfig* outBaseConfig) const
    {
        if (auto* config = azrtti_cast<TextMeshConfiguration*>(outBaseConfig))
        {
            *config = m_configuration;
            return true;
        }
        return false;
    }

    void TextMeshComponent::Init()
    {
    }

    void TextMeshComponent::Activate()
    {
        m_renderProxy = aznew TextMeshRenderProxy();
        m_renderProxy->Activate(GetEntityId(), m_configuration);
        AZ::Render::MaterialConsumerRequestBus::Handler::BusConnect(GetEntityId());
        AZ::Render::MaterialComponentNotificationBus::Handler::BusConnect(GetEntityId());
        AZ::TransformNotificationBus::Handler::BusConnect(GetEntityId());
        AZ::Render::MaterialConsumerNotificationBus::Event(
            GetEntityId(), &AZ::Render::MaterialConsumerNotifications::OnMaterialAssignmentSlotsChanged);
        RebuildMesh();
    }

    void TextMeshComponent::Deactivate()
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
    }

    void TextMeshComponent::RebuildMesh()
    {
        if (!m_renderProxy)
        {
            return;
        }

        m_renderProxy->SetConfiguration(m_configuration);
        m_renderProxy->Activate(GetEntityId(), m_configuration);
        const TextMeshRenderProxy::RefreshResult refreshResult = m_renderProxy->Refresh();
        if (refreshResult == TextMeshRenderProxy::RefreshResult::Success)
        {
            ApplyCurrentMaterials();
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

    void TextMeshComponent::OnTick([[maybe_unused]] float deltaTime, [[maybe_unused]] AZ::ScriptTimePoint time)
    {
        if (m_renderProxy)
        {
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

    void TextMeshComponent::OnTransformChanged(const AZ::Transform&, const AZ::Transform& world)
    {
        if (m_renderProxy)
        {
            m_renderProxy->OnTransformChanged(world);
        }
    }

    AZ::Render::MaterialAssignmentMap TextMeshComponent::GetCurrentMaterialMap() const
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

    void TextMeshComponent::ApplyCurrentMaterials()
    {
        if (m_renderProxy)
        {
            m_renderProxy->ApplyMaterialAssignments(GetCurrentMaterialMap());
        }
    }

    AZ::Render::MaterialAssignmentId TextMeshComponent::FindMaterialAssignmentId(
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

    AZ::Render::MaterialAssignmentLabelMap TextMeshComponent::GetMaterialLabels() const
    {
        return {
            { AZ::Render::DefaultMaterialAssignmentId, TextMaterialSlotLabel },
            { AZ::Render::MaterialAssignmentId::CreateFromStableIdOnly(TextMaterialSlotStableId), TextMaterialSlotLabel }
        };
    }

    AZ::Render::MaterialAssignmentMap TextMeshComponent::GetDefaultMaterialMap() const
    {
        AZ::Render::MaterialAssignmentMap materialMap;
        AZ::Data::Asset<AZ::RPI::MaterialAsset> materialAsset = m_configuration.m_materialAsset;
        if (!materialAsset.GetId().IsValid())
        {
            materialAsset = GetTextMeshComponentFallbackMaterialAsset();
        }

        if (materialAsset.GetId().IsValid())
        {
            materialMap[AZ::Render::DefaultMaterialAssignmentId] = AZ::Render::MaterialAssignment(materialAsset);
            materialMap[AZ::Render::MaterialAssignmentId::CreateFromStableIdOnly(TextMaterialSlotStableId)] =
                AZ::Render::MaterialAssignment(materialAsset);
        }
        return materialMap;
    }

    AZStd::unordered_set<AZ::Name> TextMeshComponent::GetModelUvNames() const
    {
        return {};
    }

    void TextMeshComponent::OnMaterialsEdited()
    {
        ApplyCurrentMaterials();
    }

    void TextMeshComponent::OnMaterialsUpdated([[maybe_unused]] const AZ::Render::MaterialAssignmentMap& materials)
    {
        ApplyCurrentMaterials();
    }

    void TextMeshComponent::OnMaterialPropertiesUpdated([[maybe_unused]] const AZ::Render::MaterialAssignmentMap& materials)
    {
        ApplyCurrentMaterials();
    }
} // namespace TextMesh
