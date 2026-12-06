
// Copyright, Theodore H. Smith 2025.
// Released under jeebox-licence http://jeebox.org/licence.txt


#ifndef AS_LIBRARY
#include "JB_Umbrella.hpp"
#include <stdarg.h>

extern "C" {


void* JB_dylib_Load (JB_Dylib* Self, JB_String* Name) {
	if (JB_Str_IsC(Name))
		return dlsym(Self->_handle, (const char*)(Name->Addr));
    uint8 Buffer[PATH_MAX];
    char* tmp = (char*)JB_FastFileString( Name, Buffer );
    if (!tmp)
		return 0;
	return dlsym(Self->_handle, tmp);
}

void JB_dylib_Close (JB_Dylib* Self) {
	if (Self->_handle) {
		dlclose(Self->_handle);
		Self->_handle = 0;
	}
}

const char* JB_dylib_Error (JB_Dylib* Self) {
	return dlerror();
}

bool JB_dylib_Open (JB_Dylib* Self, JB_String* Path, int Mode) {
	uint8 Buffer[PATH_MAX];
	char* tmp = 0; // must be 0 for dlopen to read from the apps funcs.
	if (JB_Str_Length(Path)) {
		tmp = (char*)JB_FastFileString( Path, Buffer );
		if (!tmp)
			return false;
	}

	JB_dylib_Close(Self);
	auto R = dlopen(tmp, Mode);
	Self->_handle = R;
//	if (R) {
//		Dl_info Info = {};
//		int Err = dladdr(R, &Info);  /// does not work reliably
//		if (Err) {
//			JB_SetRef(Self->_LibPath, JB_StrC(Info.dli_fname));
//		}
//	}
	return R;
}

}

#endif

