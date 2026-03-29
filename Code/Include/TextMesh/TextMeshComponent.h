/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <TextMesh/TextMeshConfiguration.h>
#include <TextMesh/TextMeshTypeIds.h>

#include <AtomLyIntegration/CommonFeatures/Material/MaterialAssignment.h>
#include <AtomLyIntegration/CommonFeatures/Material/MaterialComponentBus.h>
#include <AzCore/Component/Component.h>
#include <AzCore/Component/TransformBus.h>
#include <AzCore/Component/TickBus.h>

namespace TextMesh
{
    class TextMeshRenderProxy;

    class TextMeshComponent
        : public AZ::Component
        , private AZ::TickBus::Handler
        , private AZ::TransformNotificationBus::Handler
        , private AZ::Render::MaterialConsumerRequestBus::Handler
        , private AZ::Render::MaterialComponentNotificationBus::Handler
    {
    public:
        AZ_COMPONENT(TextMeshComponent, TextMeshComponentTypeId);

        TextMeshComponent() = default;
        ~TextMeshComponent() override;
        explicit TextMeshComponent(const TextMeshConfiguration& configuration);

        static void Reflect(AZ::ReflectContext* context);

        static void GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided);
        static void GetIncompatibleServices(AZ::ComponentDescriptor::DependencyArrayType& incompatible);
        static void GetRequiredServices(AZ::ComponentDescriptor::DependencyArrayType& required);
        static void GetDependentServices(AZ::ComponentDescriptor::DependencyArrayType& dependent);

        void SetConfiguration(const TextMeshConfiguration& configuration);
        const TextMeshConfiguration& GetConfiguration() const;

        bool ReadInConfig(const AZ::ComponentConfig* baseConfig) override;
        bool WriteOutConfig(AZ::ComponentConfig* outBaseConfig) const override;

        void Init() override;
        void Activate() override;
        void Deactivate() override;

        void RebuildMesh();

    private:
        AZ::Render::MaterialAssignmentMap GetCurrentMaterialMap() const;
        void ApplyCurrentMaterials();

        void OnTick(float deltaTime, AZ::ScriptTimePoint time) override;
        void OnTransformChanged(const AZ::Transform& local, const AZ::Transform& world) override;
        AZ::Render::MaterialAssignmentId FindMaterialAssignmentId(
            AZ::Render::MaterialAssignmentLodIndex lod, const AZStd::string& label) const override;
        AZ::Render::MaterialAssignmentLabelMap GetMaterialLabels() const override;
        AZ::Render::MaterialAssignmentMap GetDefaultMaterialMap() const override;
        AZStd::unordered_set<AZ::Name> GetModelUvNames() const override;
        void OnMaterialsEdited() override;
        void OnMaterialsUpdated(const AZ::Render::MaterialAssignmentMap& materials) override;
        void OnMaterialPropertiesUpdated(const AZ::Render::MaterialAssignmentMap& materials) override;

        TextMeshConfiguration m_configuration;
        TextMeshRenderProxy* m_renderProxy = nullptr;
    };
} // namespace TextMesh
