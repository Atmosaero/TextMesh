/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <TextMesh/TextMeshConfiguration.h>

#include <AzCore/Math/Aabb.h>
#include <AzCore/Math/Vector2.h>
#include <AzCore/Math/Vector3.h>
#include <AzCore/Math/Vector4.h>

namespace TextMesh
{
    struct GeneratedTextMesh
    {
        AZStd::vector<AZ::Vector3> m_positions;
        AZStd::vector<AZ::Vector3> m_normals;
        AZStd::vector<AZ::Vector4> m_tangents;
        AZStd::vector<AZ::Vector2> m_uvs;
        AZStd::vector<AZ::u32> m_indices;
        AZ::Aabb m_localAabb = AZ::Aabb::CreateNull();

        bool IsValid() const;
    };

    bool BuildTextMeshGeometry(const TextMeshConfiguration& configuration, GeneratedTextMesh& outMesh, AZStd::string& outError);

    bool BuildTextModelAsset(
        const AZ::EntityId& entityId,
        const GeneratedTextMesh& mesh,
        const AZ::Data::Asset<AZ::RPI::MaterialAsset>& materialAsset,
        AZ::Data::Asset<AZ::RPI::ModelAsset>& outModelAsset,
        AZStd::string& outError);
} // namespace TextMesh
