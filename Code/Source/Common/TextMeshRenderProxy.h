/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Atom/Feature/Mesh/MeshFeatureProcessorInterface.h>
#include <Atom/RPI.Reflect/Model/ModelAsset.h>
#include <AtomLyIntegration/CommonFeatures/Material/MaterialAssignment.h>
#include <TextMesh/TextMeshConfiguration.h>

#include <AzCore/Asset/AssetCommon.h>
#include <AzCore/Component/TickBus.h>

namespace AZ::RPI
{
    class Scene;
}

namespace TextMesh
{
    class TextMeshRenderProxy
        : private AZ::Data::AssetBus::MultiHandler
        , private AZ::SystemTickBus::Handler
    {
    public:
        enum class RefreshResult
        {
            Success,
            RetryLater,
            FailedFinal
        };

        void Activate(AZ::EntityId entityId, const TextMeshConfiguration& configuration);
        void Deactivate();

        void SetConfiguration(const TextMeshConfiguration& configuration);
        RefreshResult Refresh();
        void ApplyMaterialAssignments(const AZ::Render::MaterialAssignmentMap& materials);
        void OnTransformChanged(const AZ::Transform& worldTransform);

    private:
        void OnAssetReady(AZ::Data::Asset<AZ::Data::AssetData> asset) override;
        void OnAssetReloaded(AZ::Data::Asset<AZ::Data::AssetData> asset) override;
        void OnSystemTick() override;

        void ReleaseMesh();
        bool EnsureFeatureProcessor();
        void UpdateMaterialAssetSubscription();
        void QueueRefresh();

        AZ::EntityId m_entityId;
        TextMeshConfiguration m_configuration;
        AZ::Data::AssetId m_subscribedMaterialAssetId;
        bool m_refreshQueued = false;
        AZ::RPI::Scene* m_scene = nullptr;
        AZ::Render::MeshFeatureProcessorInterface* m_meshFeatureProcessor = nullptr;
        AZ::Render::MeshFeatureProcessorInterface::MeshHandle m_meshHandle;
        AZ::Data::Asset<AZ::RPI::ModelAsset> m_modelAsset;
    };
} // namespace TextMesh
