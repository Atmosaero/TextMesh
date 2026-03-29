/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <TextMesh/TextMeshTypeIds.h>

#include <Atom/RPI.Reflect/Material/MaterialAsset.h>
#include <AzCore/Component/Component.h>
#include <AzCore/RTTI/RTTI.h>
#include <AzCore/std/string/string.h>

namespace AZ
{
    class ReflectContext;
}

namespace TextMesh
{
    class FontAsset
    {
    public:
        AZ_TYPE_INFO(FontAsset, TextMeshFontAssetTypeId);

        static const char* GetFileFilter()
        {
            return "*.font";
        }
    };

    enum class HorizontalAlignment : AZ::u8
    {
        Left = 0,
        Center,
        Right
    };

    class TextMeshConfiguration
        : public AZ::ComponentConfig
    {
    public:
        AZ_RTTI(TextMeshConfiguration, TextMeshConfigurationTypeId, AZ::ComponentConfig);
        AZ_CLASS_ALLOCATOR(TextMeshConfiguration, AZ::SystemAllocator);

        static void Reflect(AZ::ReflectContext* context);

        AZStd::string m_text;
        AZStd::string m_fontPath = "@engroot@/Assets/Engine/Fonts/default.font";
        AZ::Data::Asset<AZ::RPI::MaterialAsset> m_materialAsset;
        float m_fontPixelHeight = 4.0f;
        float m_depth = 0.5f;
        float m_curveTolerance = 0.1f;
        float m_lineSpacingMultiplier = 1.0f;
        float m_letterSpacing = 0.0f;
        HorizontalAlignment m_alignment = HorizontalAlignment::Left;
        bool m_centerPivot = false;
    };
} // namespace TextMesh
