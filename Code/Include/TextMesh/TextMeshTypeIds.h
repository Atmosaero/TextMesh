
#pragma once

namespace TextMesh
{
    // System Component TypeIds
    inline constexpr const char* TextMeshSystemComponentTypeId = "{C536A3BC-70F1-4E16-ACF3-137FB93A5661}";
    inline constexpr const char* TextMeshEditorSystemComponentTypeId = "{AFBB1F96-7023-434C-A171-71153B4458D8}";
    inline constexpr const char* TextMeshComponentTypeId = "{26003A6A-A32F-4105-8873-1B016B75D7A8}";
    inline constexpr const char* TextMeshEditorComponentTypeId = "{1465C2B5-F4C5-4A64-BDBF-C3295766D97C}";
    inline constexpr const char* TextMeshConfigurationTypeId = "{B2843E7B-7484-4936-8B3B-3B6E52110C52}";
    inline constexpr const char* TextMeshFontAssetTypeId = "{4B5401BE-E48B-4377-8B98-B33CD3F6E8D3}";

    // Module derived classes TypeIds
    inline constexpr const char* TextMeshModuleInterfaceTypeId = "{F6C11189-2E7C-4E3C-ABED-5A675639274D}";
    inline constexpr const char* TextMeshModuleTypeId = "{615FFF41-A647-4DED-9AE2-070B5213FEA4}";
    // The Editor Module by default is mutually exclusive with the Client Module
    // so they use the Same TypeId
    inline constexpr const char* TextMeshEditorModuleTypeId = TextMeshModuleTypeId;

    // Interface TypeIds
    inline constexpr const char* TextMeshRequestsTypeId = "{A6EC05CC-FC4B-43DB-99E6-814FBA1AC75F}";
} // namespace TextMesh
