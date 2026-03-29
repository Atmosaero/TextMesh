
#include <TextMesh/TextMeshTypeIds.h>
#include <TextMeshModuleInterface.h>
#include "TextMeshSystemComponent.h"

namespace TextMesh
{
    class TextMeshModule
        : public TextMeshModuleInterface
    {
    public:
        AZ_RTTI(TextMeshModule, TextMeshModuleTypeId, TextMeshModuleInterface);
        AZ_CLASS_ALLOCATOR(TextMeshModule, AZ::SystemAllocator);
    };
}// namespace TextMesh

#if defined(O3DE_GEM_NAME)
AZ_DECLARE_MODULE_CLASS(AZ_JOIN(Gem_, O3DE_GEM_NAME), TextMesh::TextMeshModule)
#else
AZ_DECLARE_MODULE_CLASS(Gem_TextMesh, TextMesh::TextMeshModule)
#endif
