
// Copyright, Theodore H. Smith 2019.
// Released under jeebox-licence http://jeebox.org/licence.txt


#include "JB_Umbrella.hpp"
#include <execinfo.h>

#ifndef AS_LIBRARY
#include <stdio.h>
#include <unistd.h>
#include <syslog.h>
#include <signal.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>
#include <sys/stat.h>
#include <pwd.h>
#include <sys/mman.h>
#include <string>
#include <iostream>
#include "PicoMsg.h"

#if __linux__
	#include <sys/mman.h>
	#include <sys/sendfile.h>
	#include <linux/limits.h>
#endif

#define kMsgPassAllow   1
#define kStdOutSilence  4
#define kStdOutPassThru 8
#define kStdOutAny      12
#define kStdErrSilence  16
#define kStdErrPassThru 32
#define kStdErrSpeedie  64
#define kStdErrModes    48
#define kOwnGroup		128		// unused right now.



extern "C" {
bool				CanASMBKPT = true;



JBClassPlace( JB_UnixProcess,	JB_Object,	"Process",	JB_Sh_Destructor,	JB_Sh_Render );


JB_String* JB_Sh_Render (JB_UnixProcess* Self, FastString* Fs_in) {
	FastString* Fs = JB_FS__FastNew(Fs_in);
	JB_FS_AppendCString(Fs, "PID: ");
	JB_FS_AppendIntegerAsText(Fs, JB_Sh_PID(Self), 1);
	JB_FS_AppendByte(Fs, '\n');
	JB_FS_AppendString(Fs, Self->Path);
	JB_FS_AppendByte(Fs, ' ');
	JB_Array_Render(Self->Args, Fs);
	return JB_FS_SmartResult(Fs, Fs_in);
}


void JB_App__SetCanBreak (bool b) {
	CanASMBKPT = b;
}


int JB_Sh_Status (JB_UnixProcess* F) {
	if (F)
		return PicoStatus(F->Pico);
	return ESRCH;
}

int JB_Sh_PID (JB_UnixProcess* F) {
	PicoProcStats S;
	PicoStatus(F->Pico, &S);
	return S.PID;
}

 
int JB_Sh_Kill (JB_UnixProcess* F, int Code) {
	PicoProcStats S;
	PicoStatus(F->Pico, &S);
	if (S.Status == -1) {
		PicoConfig* M = (PicoConfig*)F->Pico;
		if (Code > 0)
			M->SocketStatus = Code;
		return JB_Kill(S.PID);
	}
	return -1;
}


////*&(^!@^*& ^^^^^^^ PiD ^^^^^^^^
//// BATCHES LOST CONTROL

JB_StringC* JB_Err_SignalName (int Sig) {
	const char* S = "NormalExit";
	if (Sig) {
		Sig &= ~128;
		S = "UnknownSignal";
		if (Sig)
			S = strsignal(Sig);
	}
	return JB_StrC(S);
}


JB_StringC* JB_Err_Name (int Err) {
	if (Err >= 128)
		return JB_Err_SignalName(Err);
	return JB_StrC(JB_strerror(Err));
}

int JB_Signal(int PID, int sig) {
	return kill(PID, sig);
}


JB_String* JB_App__Readline() {
    std::string L;
    if (std::getline(std::cin, L))
        return JB_Str_CopyFromPtr((uint8*)L.c_str(), (int)L.length());
    return JB_Str__Error();
}



void JB_App__SetThreadName(JB_String* self) {
	require0(JB_Str_Length(self));
	u8 CName[PATH_MAX];
	auto tmp = (const char*)JB_FastFileString(self, CName);
	if (tmp) {
		CName[16] = 0; // in case its too long.
	#if __APPLE__
		pthread_setname_np(tmp); // why?
	#else
		pthread_setname_np(pthread_self(), tmp);
	#endif
	}
}


void JB_Flow__Report (u8* Addr, int Length);
#ifndef ARG_MAX
	#define ARG_MAX 128 * 1024
#endif


void JB_Platform__Log(JB_String* Message, JB_String* Title);
static const char** CreateArgs (JB_String* self, Array* R) {
	int N = JB_Array_Length(R);
	const char** PtrSpace = (const char**)JB_Realloc(0, sizeof(const char*) * (N+2));
	if (!PtrSpace)
		return 0;
	
	auto Orig2 = PtrSpace;
	
	
	for_(N+1) {
		auto N = (int)JB_Str_Length(self);
		if (i == 0 or N) {
			PtrSpace[i] = (const char*)JB_Str_Address(self);
		}
		self = (JB_String*)JB_Array_Value(R, i);
	}
	
#ifndef AS_LIBRARY
	JB_Flow__Report((u8*)Orig2, (int)(PtrSpace-Orig2));
#endif
	
    return PtrSpace;
}


const char** JB_Sh__CreateArgs (JB_UnixProcess* self) {
	return CreateArgs(self->Path, self->Args);
}


int JB_Kill (int PID) {
	if (PID <= 0)
		return -1;

	// should this be in pico?
	// seems like it?
	
	int ch_pg = getpgid(PID);
	int err = 0;
	if (getpgid(0) == ch_pg) // don't kill self!
		err = kill(PID, SIGKILL);
	  else
		err = killpg(ch_pg, SIGKILL); // better to kill entire group.
	return errno & err; // err will be -1 or 0
}


// moved all the horrible unix stuff over to pico :)
int JB_Sh_StartProcess (JB_UnixProcess* S) {
	const char** ArgV = JB_Sh__CreateArgs(S);
	if (!ArgV) return E2BIG;
	int Mode = S->Mode ^ kMsgPassAllow;
	// its more handy to activate MsgPassing explicitly, than default to true.
	// however, pico has it default to true.

	int ChildID = PicoExec(S->Pico, 0, ArgV, Mode&kMsgPassAllow, (Mode>>2)&3, (Mode>>4)&3);
	byte Result = 0;
	if (ChildID < 0) {
		Result = errno;
		JB_ErrorHandleFile(S->Path, nil, 0, nil, "run");
	}

	JB_Free(ArgV);
	return Result;
}


static JB_String* ReadPico (PicoMessage M) {
	if (M)
		return JB_Str__Freeable((uint8*)M.Data, M.Length);
	return JB_Str__Empty();
}

JB_String* JB_Sh_ReadStdErr (JB_UnixProcess* self) {
	return ReadPico(PicoStdErr(self->Pico));
}

JB_String* JB_Sh_ReadStdOut (JB_UnixProcess* self) {
	return ReadPico(PicoStdOut(self->Pico));
}


int JB_Str_System(JB_String* self) { // needz escape params manually...
    uint8 Buffer[PATH_MAX];
    uint8* Result = JB_FastFileString(self, Buffer);
    if (Result) {
		int ugh = system((const char*)Result);
		return WEXITSTATUS(ugh);
    }
    return errno;
}



int JB_Str_Execute (JB_String* self, Array* R, FastString* Out, FastString* ErrsIn, int Mode, Date TimeOut) {
	if (Out)  Mode&=~kStdOutAny; else if (!(Mode&kStdOutAny)) Mode |= kStdOutPassThru;

	if (ErrsIn) Mode&=~kStdErrModes; else if (!(Mode&kStdErrModes)) Mode |= kStdErrPassThru;
	Mode |= (Mode&kStdErrSpeedie)>>1; // kStdErrSpeedie implies kStdErrPassThru
	
	auto Sh = JB_Sh_Constructor(0, self, Mode&~kStdErrPassThru, R, nil); // clear passthru, so we handle it.
	byte Error = JB_Sh_StartProcess(Sh);
	if (Error) {
		JB_SetRef(Sh, 0);
		return Error;
	}
	
	auto Errs = ErrsIn;
	if (!Errs and ((Mode&kStdErrModes)==kStdErrPassThru))
		Errs = JB_FS_ConstructorSize(0, 0); // we wanna collect errors, even if pass-thru
	
	Date ExitAfter = 0;
	if (TimeOut > 0)
		ExitAfter = JB_Date__Now() + TimeOut;

	while (TimeOut >= 0) {					// allow -1 time out which instantly exits...
		int ReadAny = 0;
		if (Errs)
			ReadAny = PicoStdErr(Sh->Pico, (PicoAppenderFn)JB_FS_WriteAlloc_, Errs).Length;
		if (Out)
			ReadAny += PicoStdOut(Sh->Pico, (PicoAppenderFn)JB_FS_WriteAlloc_, Out).Length;
		if (!ReadAny and JB_Sh_Status(Sh) >= 0)
			break;
		if (TimeOut > 0) {
			auto Now = JB_Date__Now();
			if (ReadAny)
				ExitAfter = Now + TimeOut;
			  else if (Now >= ExitAfter)
				break;
		}
		JB_Date__Sleep(1);
	}

	int Exit = PicoStatus(Sh->Pico);
	if ((Mode&kStdErrModes) == kStdErrPassThru) {
		void JB_Rec__ExecuteError(JB_String* Path, JB_String* Desc, int Mode);
		if (JB_FS_Length(Errs)) {
			if (Exit&128)
				Mode &= ~kStdErrSpeedie; // speedie doesn't output crashes in speedie syntax
			JB_Rec__ExecuteError(self, JB_FS_GetResult(Errs), Mode);
		}
	}

	if (!ErrsIn and Errs)
		JB_FS_Destructor(Errs);
	
	JB_Sh_Destructor(Sh);
	if (Exit > 128)									// died from a signal. Perhaps a SEGFAULT.
		JB_ErrorHandleFile(self, nil, Exit, "crashed", "running");
	return Exit;
}


///*(^&£^/ UnixProcess vvvvv >>>>>>>

static const char* MiniName (JB_String* Path) {
	int N = Path->Length;
	auto S = (const char*)Path->Addr;
	while (--N >= 0) {
		auto C = S[N];
		if (C == '/')
			return S+N+1;
	}
	return S;
}


JB_UnixProcess* JB_Sh_Constructor (JB_UnixProcess* self, JB_String* Path, byte Mode, Array* Args, PicoComms* Comms) {
	JB_New2(JB_UnixProcess);
	JB_List_Constructor(self, 0);
	auto Mine = JB_Array_Constructor0(0);
	self->Args = JB_Incr(Mine);
	int N = JB_Array_Length(Args);
	for (int i = 0; i < N; i++) {
		JB_Array_Append(Mine, JB_Str_ZeroTerm((JB_String*)JB_Array_Value(Args,i)));
	}
	
	self->Path = JB_Incr(JB_Str_ZeroTerm(Path));
	self->Mode = Mode;
#ifndef AS_LIBRARY
	if (!Comms)
		Comms = PicoCreate(MiniName(Path));
#endif
	self->Pico = Comms;
	self->UserFlags = 0;
	return self;
}


void JB_Sh_Destructor (JB_UnixProcess* self) {
	JB_Decr(self->Path);
	JB_Decr(self->Args);
#ifndef AS_LIBRARY
	PicoKill(self->Pico);
#endif
	PicoDestroy(self->Pico);
}


bool JB_App__TurnInto (JB_String* self, Array* R) {
	auto argv = CreateArgs(JB_Str_ZeroTerm(self), R);
	if (argv) {
		execvp(argv[0], (char* const*)argv);
		// continue if failed to run.
		JB_ErrorHandleFile(self, nil, 0, nil, "running");
		JB_Free(argv);
	}
	return false;	
}

bool JB_IsTerminal(int FD) {
    return isatty(FD);
}

}

#else
extern "C" void JB_CrashTracer() {}
#endif

extern "C" const char** JB_App__BackTrace(void** space, int* size) {
    *size = backtrace( space, *size );
    return (const char**)backtrace_symbols( space, *size );
}

