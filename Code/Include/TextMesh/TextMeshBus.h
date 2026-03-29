
#pragma once

#include <TextMesh/TextMeshTypeIds.h>

#include <AzCore/EBus/EBus.h>
#include <AzCore/Interface/Interface.h>

namespace TextMesh
{
    class TextMeshRequests
    {
    public:
        AZ_RTTI(TextMeshRequests, TextMeshRequestsTypeId);
        virtual ~TextMeshRequests() = default;
        // Put your public methods here
    };

    class TextMeshBusTraits
        : public AZ::EBusTraits
    {
    public:
        //////////////////////////////////////////////////////////////////////////
        // EBusTraits overrides
        static constexpr AZ::EBusHandlerPolicy HandlerPolicy = AZ::EBusHandlerPolicy::Single;
        static constexpr AZ::EBusAddressPolicy AddressPolicy = AZ::EBusAddressPolicy::Single;
        //////////////////////////////////////////////////////////////////////////
    };

    using TextMeshRequestBus = AZ::EBus<TextMeshRequests, TextMeshBusTraits>;
    using TextMeshInterface = AZ::Interface<TextMeshRequests>;

} // namespace TextMesh
