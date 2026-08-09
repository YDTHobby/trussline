# Extend Trussline's OGRE 14.5.2 KTX preference across proxy resource groups.
#
# Terrain creates Texture resources in the Cache group even though the authored
# layer files remain in the terrain bundle. The first preference patch checked
# only Texture::mGroup, so it could not see a KTX sibling in the bundle. Resolve
# the group that owns the authored filename first, then require and open the
# sibling from that same group. This preserves mod isolation: an unrelated base
# KTX cannot shadow a mod texture merely because it has the same basename.

if(NOT DEFINED OGRE_SRC)
    message(FATAL_ERROR "OGRE_SRC must point at the pinned OGRE source tree.")
endif()

set(_source "${OGRE_SRC}/OgreMain/src/OgreTexture.cpp")
if(NOT EXISTS "${_source}")
    message(FATAL_ERROR
        "Cannot patch OGRE texture owner-group resolution: ${_source} does not exist. "
        "Check the OGRE version pin before updating this patch.")
endif()

file(READ "${_source}" _source_src)
if(_source_src MATCHES "Trussline: resolve the authored texture's owning group")
    message(STATUS "OGRE: compressed-texture owner-group patch already present.")
    return()
endif()

set(_needle [=[        String _tl_name = name;
        String _tl_ext = ext;
        if (!ext.empty() && ext != "ktx")
        {
            String _tl_base, _tl_discard;
            StringUtil::splitBaseFilename(name, _tl_base, _tl_discard);
            const String _tl_ktx = _tl_base + ".ktx";
            if (ResourceGroupManager::getSingleton().resourceExists(mGroup, _tl_ktx))
            {
                _tl_name = _tl_ktx;
                _tl_ext = "ktx";
            }
        }

        DataStreamPtr dstream = ResourceGroupManager::getSingleton().openResource(_tl_name, mGroup, this);]=])

set(_replacement [=[        String _tl_name = name;
        String _tl_ext = ext;
        String _tl_group = mGroup;
        ResourceGroupManager &_tl_resources = ResourceGroupManager::getSingleton();

        // Trussline: resolve the authored texture's owning group. Terrain and
        // other proxy resources may have mGroup=Cache while their bytes and
        // compressed sibling live together in a content bundle.
        if (!_tl_resources.resourceExists(_tl_group, name) &&
            _tl_resources.resourceExistsInAnyGroup(name))
        {
            _tl_group = _tl_resources.findGroupContainingResource(name);
        }

        if (!ext.empty() && ext != "ktx")
        {
            String _tl_base, _tl_discard;
            StringUtil::splitBaseFilename(name, _tl_base, _tl_discard);
            const String _tl_ktx = _tl_base + ".ktx";
            if (_tl_resources.resourceExists(_tl_group, _tl_ktx))
            {
                _tl_name = _tl_ktx;
                _tl_ext = "ktx";
            }
        }

        DataStreamPtr dstream = _tl_resources.openResource(_tl_name, _tl_group, this);]=])

string(FIND "${_source_src}" "${_needle}" _needle_at)
if(_needle_at EQUAL -1)
    message(FATAL_ERROR
        "Cannot patch OGRE texture owner-group resolution: the first Trussline "
        "KTX preference patch is missing or no longer matches OGRE 14.5.2.")
endif()
string(REPLACE "${_needle}" "${_replacement}" _source_src "${_source_src}")
file(WRITE "${_source}" "${_source_src}")

message(STATUS "OGRE: compressed-texture lookup follows the authored resource group.")
