# MyGUI 3.4.3's OGRE adapter returns the native HardwarePixelBuffer lock
# pointer directly to callers. MyGUI then writes using its requested format,
# but OGRE may select a different native format (notably under SwiftShader).
# The resulting byte-count mismatch overruns the lock. Keep a CPU PixelBox in
# MyGUI's declared format and let OGRE convert it during blitFromMemory().

if(NOT DEFINED MYGUI_SRC)
    message(FATAL_ERROR "MYGUI_SRC must point at the pinned MyGUI source tree.")
endif()

set(_header
    "${MYGUI_SRC}/Platforms/Ogre/OgrePlatform/include/MyGUI_OgreTexture.h")
set(_source
    "${MYGUI_SRC}/Platforms/Ogre/OgrePlatform/src/MyGUI_OgreTexture.cpp")
foreach(_file IN ITEMS "${_header}" "${_source}")
    if(NOT EXISTS "${_file}")
        message(FATAL_ERROR
            "Cannot patch MyGUI OGRE texture locks: ${_file} does not exist.")
    endif()
endforeach()

file(READ "${_header}" _header_src)
if(NOT _header_src MATCHES "mTmpDataIsWrite")
    set(_needle [=[		Ogre::PixelBox mTmpData;
	};]=])
    set(_replacement [=[		Ogre::PixelBox mTmpData;
		bool mTmpDataIsWrite{false};
	};]=])
    string(REPLACE "${_needle}" "${_replacement}" _header_patched
        "${_header_src}")
    if(_header_patched STREQUAL _header_src)
        message(FATAL_ERROR
            "Cannot patch MyGUI OGRE texture header: MyGUI 3.4.3 did not "
            "match exactly.")
    endif()
    file(WRITE "${_header}" "${_header_patched}")
endif()

file(READ "${_source}" _source_src)
if(NOT _source_src MATCHES "Trussline: use a CPU PixelBox in MyGUI's format")
    set(_lock_needle [=[	void* OgreTexture::lock(TextureUsage _access)
	{
		if (_access == TextureUsage::Write)
		{
			return mTexture->getBuffer()->lock(Ogre::HardwareBuffer::HBL_WRITE_ONLY);
		}

		// здесь проверить режим создания, и возможно так залочить без пиксель бокса

		// для чтения копируем в пиксель бокс
		delete[] (uint8*)mTmpData.data;
		mTmpData.data = nullptr;

		mTmpData =
			Ogre::PixelBox(mTexture->getWidth(), mTexture->getHeight(), mTexture->getDepth(), mTexture->getFormat());
		mTmpData.data = new uint8[mTexture->getBuffer()->getSizeInBytes()];

		mTexture->getBuffer()->blitToMemory(mTmpData);

		return mTmpData.data;
	}]=])
    set(_lock_replacement [=[	void* OgreTexture::lock(TextureUsage _access)
	{
		delete[] (uint8*)mTmpData.data;
		mTmpData.data = nullptr;

		// Trussline: use a CPU PixelBox in MyGUI's format. OGRE may choose a
		// different native texture format, so exposing its raw lock lets MyGUI
		// write the wrong byte count. blitFromMemory performs the conversion.
		mTmpData = Ogre::PixelBox(
			mTexture->getWidth(), mTexture->getHeight(), mTexture->getDepth(), mPixelFormat);
		mTmpData.data = new uint8[mTmpData.getConsecutiveSize()];
		mTmpDataIsWrite = _access == TextureUsage::Write;

		if (!mTmpDataIsWrite)
			mTexture->getBuffer()->blitToMemory(mTmpData);

		return mTmpData.data;
	}]=])
    string(REPLACE "${_lock_needle}" "${_lock_replacement}" _source_patched
        "${_source_src}")
    if(_source_patched STREQUAL _source_src)
        message(FATAL_ERROR
            "Cannot patch MyGUI OGRE texture lock: MyGUI 3.4.3 did not match "
            "exactly.")
    endif()
    set(_source_src "${_source_patched}")

    set(_unlock_needle [=[	void OgreTexture::unlock()
	{
		if (mTexture->getBuffer()->isLocked())
		{
			mTexture->getBuffer()->unlock();
		}
		else
		{
			delete[] (uint8*)mTmpData.data;
			mTmpData.data = nullptr;
		}
	}]=])
    set(_unlock_replacement [=[	void OgreTexture::unlock()
	{
		if (mTmpData.data != nullptr)
		{
			if (mTmpDataIsWrite)
				mTexture->getBuffer()->blitFromMemory(mTmpData);

			delete[] (uint8*)mTmpData.data;
			mTmpData.data = nullptr;
			mTmpDataIsWrite = false;
		}
	}]=])
    string(REPLACE "${_unlock_needle}" "${_unlock_replacement}"
        _source_patched "${_source_src}")
    if(_source_patched STREQUAL _source_src)
        message(FATAL_ERROR
            "Cannot patch MyGUI OGRE texture unlock: MyGUI 3.4.3 did not "
            "match exactly.")
    endif()
    set(_source_src "${_source_patched}")

    set(_is_locked_needle [=[	bool OgreTexture::isLocked() const
	{
		return mTexture->getBuffer()->isLocked();
	}]=])
    set(_is_locked_replacement [=[	bool OgreTexture::isLocked() const
	{
		return mTmpData.data != nullptr;
	}]=])
    string(REPLACE "${_is_locked_needle}" "${_is_locked_replacement}"
        _source_patched "${_source_src}")
    if(_source_patched STREQUAL _source_src)
        message(FATAL_ERROR
            "Cannot patch MyGUI OGRE texture lock state: MyGUI 3.4.3 did not "
            "match exactly.")
    endif()

    file(WRITE "${_source}" "${_source_patched}")
    message(STATUS
        "MyGUI: OGRE texture locks now use format-safe CPU PixelBoxes.")
else()
    message(STATUS "MyGUI: format-safe OGRE texture lock patch already present.")
endif()
