# Prefer a shipped block-compressed sibling over the authored texture.
#
# `Texture::readImage` is the single choke point every texture load funnels
# through - the main name and each cubemap layer name alike. It opens
# `name` and hands `ext` to `Image::load`, which resolves the codec by
# *extension string* (`Codec::getCodec(type)`) and never sniffs magic. That is
# why a stream-level substitution cannot work: returning KTX bytes for a
# `foo.dds` request routes them into the DDS codec.
#
# So the redirect has to happen at name level, and doing it here means no
# material script changes anywhere. Every `texture foo.dds` in the base content
# keeps working, and - the reason this is worth a patch rather than a sweep over
# our own materials - so does every downloaded mod: a mod that ships its own
# `foo.dds` and no sibling simply loads its own file, while base content that
# ships only `foo.ktx` resolves through this.
#
# Shipping is therefore *replacement*, not duplication: the Android payload
# carries `foo.ktx` and drops `foo.dds`, and the desktop payload keeps the
# originals untouched (desktop D3D has no ASTC, and its conan OGRE is
# unpatched - it never looks for a sibling because none is ever present).

if(NOT DEFINED OGRE_SRC)
    message(FATAL_ERROR "OGRE_SRC must point at the pinned OGRE source tree.")
endif()

set(_source "${OGRE_SRC}/OgreMain/src/OgreTexture.cpp")

if(NOT EXISTS "${_source}")
    message(FATAL_ERROR
        "Cannot patch OGRE texture preference: ${_source} does not exist. "
        "Check the OGRE version pin before updating this patch.")
endif()

file(READ "${_source}" _source_src)

if(_source_src MATCHES "Trussline: prefer a shipped block-compressed sibling")
    message(STATUS "OGRE: compressed-texture preference patch already present.")
    return()
endif()

set(_needle [=[    void Texture::readImage(LoadedImages& imgs, const String& name, const String& ext, bool haveNPOT)
    {
        DataStreamPtr dstream = ResourceGroupManager::getSingleton().openResource(name, mGroup, this);

        imgs.push_back(Image());
        Image& img = imgs.back();
        img.load(dstream, ext);]=])

set(_replacement [=[    void Texture::readImage(LoadedImages& imgs, const String& name, const String& ext, bool haveNPOT)
    {
        // Trussline: prefer a shipped block-compressed sibling. The codec is
        // chosen from the extension string below, not from the file's magic, so
        // this substitution must happen on the *name* - swapping the stream
        // alone would feed KTX bytes to the DDS/PNG codec. Scoped to this
        // texture's own resource group, so a mod's own texture can never be
        // shadowed by a base-content sibling of the same name.
        String _tl_name = name;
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

        DataStreamPtr dstream = ResourceGroupManager::getSingleton().openResource(_tl_name, mGroup, this);

        imgs.push_back(Image());
        Image& img = imgs.back();
        img.load(dstream, _tl_ext);]=])

string(REPLACE "${_needle}" "${_replacement}" _source_patched "${_source_src}")
if(_source_patched STREQUAL _source_src)
    message(FATAL_ERROR
        "Cannot patch OGRE texture preference: Texture::readImage did not match "
        "OGRE 14.5.2 exactly.")
endif()

file(WRITE "${_source}" "${_source_patched}")
message(STATUS "OGRE: texture loads now prefer a shipped .ktx sibling.")
