/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include "TextMeshRenderProxy.h"

#include "../Clients/TextMeshBuilder.h"

#include <Atom/RPI.Public/Scene.h>
#include <AtomLyIntegration/CommonFeatures/Material/MaterialAssignment.h>
#include <AzCore/Asset/AssetManagerBus.h>
#include <AzCore/Component/TransformBus.h>
#include <AzCore/Debug/Trace.h>

namespace TextMesh
{
    namespace
    {
        constexpr const char* TextMeshRenderProxyFallbackMaterialPath = "materials/basic_grey.azmaterial";

        AZ::Data::Asset<AZ::RPI::MaterialAsset> GetTextMeshRenderProxyFallbackMaterialAsset()
        {
            static AZ::Data::Asset<AZ::RPI::MaterialAsset> fallbackMaterialAsset;
            if (!fallbackMaterialAsset.GetId().IsValid())
            {
                AZ::Data::AssetId materialAssetId;
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(
                    materialAssetId,
                    &AZ::Data::AssetCatalogRequestBus::Events::GetAssetIdByPath,
                    TextMeshRenderProxyFallbackMaterialPath,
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

    void TextMeshRenderProxy::Activate(AZ::EntityId entityId, const TextMeshConfiguration& configuration)
    {
        m_entityId = entityId;
        m_configuration = configuration;
        UpdateMaterialAssetSubscription();
    }

    void TextMeshRenderProxy::Deactivate()
    {
        AZ::Data::AssetBus::MultiHandler::BusDisconnect();
        AZ::SystemTickBus::Handler::BusDisconnect();
        ReleaseMesh();
        m_scene = nullptr;
        m_meshFeatureProcessor = nullptr;
        m_modelAsset.Release();
        m_entityId.SetInvalid();
        m_subscribedMaterialAssetId.SetInvalid();
        m_refreshQueued = false;
    }

    void TextMeshRenderProxy::SetConfiguration(const TextMeshConfiguration& configuration)
    {
        m_configuration = configuration;
        UpdateMaterialAssetSubscription();
    }

    TextMeshRenderProxy::RefreshResult TextMeshRenderProxy::Refresh()
    {
        ReleaseMesh();
        if (!EnsureFeatureProcessor())
        {
            return RefreshResult::RetryLater;
        }

        AZ::Data::Asset<AZ::RPI::MaterialAsset> materialAsset = m_configuration.m_materialAsset;
        if (!materialAsset.GetId().IsValid())
        {
            materialAsset = GetTextMeshRenderProxyFallbackMaterialAsset();
        }

        if (materialAsset.GetId().IsValid())
        {
            materialAsset.QueueLoad();
            if (!materialAsset.IsReady())
            {
                return RefreshResult::RetryLater;
            }
        }

        if (m_configuration.m_text.empty())
        {
            return RefreshResult::Success;
        }

        GeneratedTextMesh mesh;
        AZStd::string error;
        if (!BuildTextMeshGeometry(m_configuration, mesh, error))
        {
            AZ_Warning("TextMesh", false, "%s", error.c_str());
            return RefreshResult::FailedFinal;
        }

        if (!BuildTextModelAsset(m_entityId, mesh, materialAsset, m_modelAsset, error))
        {
            AZ_Warning("TextMesh", false, "%s", error.c_str());
            return RefreshResult::FailedFinal;
        }

        AZ::Render::MeshHandleDescriptor descriptor(m_modelAsset);
        descriptor.m_entityId = m_entityId;
        descriptor.m_isAlwaysDynamic = true;
        m_meshHandle = m_meshFeatureProcessor->AcquireMesh(descriptor);

        AZ::Transform worldTransform = AZ::Transform::CreateIdentity();
        AZ::TransformBus::EventResult(worldTransform, m_entityId, &AZ::TransformBus::Events::GetWorldTM);
        OnTransformChanged(worldTransform);
        m_meshFeatureProcessor->SetVisible(m_meshHandle, true);
        return RefreshResult::Success;
    }

    void TextMeshRenderProxy::ApplyMaterialAssignments(const AZ::Render::MaterialAssignmentMap& materials)
    {
        if (!m_meshFeatureProcessor || !m_meshHandle.IsValid())
        {
            return;
        }

        if (materials.empty())
        {
            m_meshFeatureProcessor->SetCustomMaterials(m_meshHandle, AZ::Render::DefaultCustomMaterialMap);
            return;
        }

        m_meshFeatureProcessor->SetCustomMaterials(m_meshHandle, AZ::Render::ConvertToCustomMaterialMap(materials));
    }

    void TextMeshRenderProxy::OnTransformChanged(const AZ::Transform& worldTransform)
    {
        if (!m_meshFeatureProcessor || !m_meshHandle.IsValid())
        {
            return;
        }

        const AZ::Transform correctedTransform = worldTransform * AZ::Transform::CreateRotationX(AZ::Constants::HalfPi);
        m_meshFeatureProcessor->SetTransform(m_meshHandle, correctedTransform);
    }

    void TextMeshRenderProxy::ReleaseMesh()
    {
        if (m_meshFeatureProcessor && m_meshHandle.IsValid())
        {
            m_meshFeatureProcessor->ReleaseMesh(m_meshHandle);
        }
    }

    bool TextMeshRenderProxy::EnsureFeatureProcessor()
    {
        m_scene = AZ::RPI::Scene::GetSceneForEntityId(m_entityId);
        if (!m_scene)
        {
            return false;
        }

        m_meshFeatureProcessor = m_scene->GetFeatureProcessor<AZ::Render::MeshFeatureProcessorInterface>();
        return m_meshFeatureProcessor != nullptr;
    }

    void TextMeshRenderProxy::OnAssetReady(AZ::Data::Asset<AZ::Data::AssetData> asset)
    {
        if (asset.GetId() == m_configuration.m_materialAsset.GetId())
        {
            QueueRefresh();
        }
    }

    void TextMeshRenderProxy::OnAssetReloaded(AZ::Data::Asset<AZ::Data::AssetData> asset)
    {
        if (asset.GetId() == m_configuration.m_materialAsset.GetId())
        {
            QueueRefresh();
        }
    }

    void TextMeshRenderProxy::OnSystemTick()
    {
        AZ::SystemTickBus::Handler::BusDisconnect();
        m_refreshQueued = false;
        Refresh();
    }

    void TextMeshRenderProxy::UpdateMaterialAssetSubscription()
    {
        const AZ::Data::AssetId materialAssetId = m_configuration.m_materialAsset.GetId();
        if (materialAssetId == m_subscribedMaterialAssetId)
        {
            return;
        }

        if (m_subscribedMaterialAssetId.IsValid())
        {
            AZ::Data::AssetBus::MultiHandler::BusDisconnect(m_subscribedMaterialAssetId);
        }

        m_subscribedMaterialAssetId = materialAssetId;
        if (m_subscribedMaterialAssetId.IsValid())
        {
            AZ::Data::AssetBus::MultiHandler::BusConnect(m_subscribedMaterialAssetId);
        }
    }

    void TextMeshRenderProxy::QueueRefresh()
    {
        if (m_refreshQueued)
        {
            return;
        }

        m_refreshQueued = true;
        if (!AZ::SystemTickBus::Handler::BusIsConnected())
        {
            AZ::SystemTickBus::Handler::BusConnect();
        }
    }
} // namespace TextMesh
