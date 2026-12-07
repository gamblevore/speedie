
/*
	Copyright (C) 2019 Theodore H. Smith.
*/


/*
Design:
	* 256 OpCodes, including a few variable length opcodes
	* r0 = 0
*/


#include "JB_Umbrella.hpp"
#define __H__  inline
#include "JB_Vectors.cpp"
#include <sys/mman.h>
#include <setjmp.h>
#include <utility>
#include <unistd.h>


extern "C" {
byte			CakeCrashCode;
CakeVM*			JB_GlobalVM;


#if !AS_LIBRARY
#pragma GCC optimize ("Os")

#define kOverFlowStack			-2
#define kStillInRange			-1
#define	VMCodePtr(V)			((ASM*)(((byte*)(V)) + 1024*1024))

#include "BitFields.h"
#include "JB_VM.h"


#if DEBUG
	#define		ı				JB_ASM_StackSanity(&vm,(CakeStack*)(r-1), Code);	Op = *Code++;   goto *JumpTable[Op>>24];
	#define StackSanity(a,b)	JB_ASM_StackSanity(a,b,0)
	int StackSanityCount;
#else
	#define		ı											Op = *Code++;   goto *JumpTable[Op>>24];
	#define StackSanity(a,b)
#endif

#include "JB_VM_Helpers.i"





ivec4* JB_ASM_Registers (CakeVM* V, bool Clear) {
	if_rare (!V)
		return 0;
	auto Ret = V->Registers;
	if (Clear)
		memset(Ret, 0xFE, sizeof(CakeRegister)*31);
	return (ivec4*)(Ret+4);
	// stack(halt), r0, stack(main), R0, R1 // don't return R0 cos we don't want them altering it.
}




int64 JB_ASM_IndexSub (CakeVM* vm, ASM* Code) {
	if (!vm) vm = JB_GlobalVM;
	Code = VMClearHigh(Code);
	ASM* Start = VMCodePtr(vm);
	return Code - Start;
}


int JB_ASM_Index (CakeVM* vm, ASM* Code) {
	int64 Diff = JB_ASM_IndexSub(vm, Code);
	if_usual ((uint64)Diff < CakeCodeMax)
		return (int)Diff;
	return -1;
}


static CakeStack* GetMaxStack (CakeVM* V) {
	auto Curr = &(V->Registers[2].Stack);
	auto End = (CakeStack*)(((byte*)(V)) + CakeStackSize-1024);
	while (true) {
		int Up = Curr->Up;
		auto Stack = Curr + Up + 1;
		if (Up < 1 or Up > 32 or Stack >= End)
			return Curr;
		Curr = Stack;
	}
}


ivec2 JB_ASM_StackSanity (CakeVM* V, CakeStack* Active, uint* PrintCode) {
#define bad(x) ({debugger; (ivec2){StepCount,x};})
#if !DEBUG
	return (ivec2){};
#else

	int OldCount = StackSanityCount++;
	if (PrintCode)
		printf("Code: %i,  Op: %u (%u)\n", OldCount, PrintCode[0]>>24, PrintCode[0]);

//	if (StackSanityCount == -1)
//		debugger;
	if (!V)
		V = JB_GlobalVM;
	auto StartCode = VMCodePtr(V);
	
	auto Base = &(V->Registers[0].Stack);
	auto Stack = Base+Base->Up;
	int StepCount = 0;
	if (Base==Stack)
		return {StepCount, -1};
	Stack++;
	int Depth = 1;
	

	while (true) {
		if (Stack <= Base)
			return bad(0);
		if (Stack >= Base + (64*1024))
			return bad(1);
		
		int CurrDepth = Stack->Depth;
		if (CurrDepth >= 1024) return bad(2);
		if (CurrDepth != Depth+1) {
			if (!Stack->Code and !Stack->StackFlags and !Stack->Depth)
				break;
			return bad(3);
		}
		Depth = CurrDepth;
		auto CurrCode = VMClearHigh(Stack->Code);

		if (CurrCode > (StartCode+CakeCodeMax-1)  or  CurrCode < StartCode)
			return bad(4);

		if (Active and Stack > Active) return bad(5);

		int Up = Stack->Up;
		if (Up > 32) return bad(6);
	
		int F = Stack->StackFlags;
		// 0xBA = base
		// 0 = NewStack
		// 1 = CallBack
		// 2 = Destructor
		// We can check these properly... later
		if (!(F == 0xBA or F == 2 or F == 1 or F == 0)) // only the last is 0
			return bad(7);

		if (Stack == Active) {
			if (Stack->Up)
				return bad(8);
			break;
		}
		
		if (!Up) { // we reached the end
			if (Active) // we missed active.
				return bad(10);
			break;
		}

		StepCount++;
		Stack += Up+1;
		int Down = Stack->Down;
		if (Down!=Up)
			return bad(9);
	}

	if (V->ActiveStack and !V->ActiveStack->Proposed) // how?
		return bad(11);
	
	return {StepCount, -1};
#endif

#undef bad
}




VMOpt int64 JB_ASM_Debug (CakeVM* V, ASM* Code, CakeRegister* r) {
	if (V->VFlags&VM_CurrentlyViewing)
		return 0;
	V->VFlags |= VM_CurrentlyViewing;

	((CakeStack*)(r))[-1].Code = Code;				// Save cutely.
	StackSanity(V, (CakeStack*)(r-1));

	auto Stack = GetMaxStack(V);
	
//	auto Stack2 = (CakeStack*)(r-1);
	int CurrLevel = V->BreakState;
	JB_ASM_SetDebug(V, 1);							// no debug during debug. (We call the VM to render objs)

	StackSanity(V, Stack);
	
	auto OldStack = V->ActiveStack;
	((CakeStack*)(r-1))->Proposed = 33; // save all registers
	V->ActiveStack = (CakeStack*)(r-1);
	int64 Rz = (V->__VIEW__)(V, Stack, 0, Code[1024*256]); 
	JB_ASM_SetDebug(V, CurrLevel);
	V->VFlags &= ~VM_CurrentlyViewing;				// Protect against pico reactivations...
	V->ActiveStack = OldStack;
	// If this isnt enough, I really think "just disable ObjRender" is the answer.
	return Rz;
}



uint* JB_ASM_SetDebug (CakeVM* V, int Level) {
	auto Rz = VMCodePtr(V) + CakeCodeMax;
	int CurrLevel = V->BreakState;
	if (CurrLevel == Level)
		return Rz;
	
	
	if_rare (!VMCanDebug(V))
		return 0;

	bool Expected = false;
	if_rare (!((V->DebugLock).compare_exchange_strong(Expected, true)))
		return 0;	// allow pico to loop until we are able to set it properly.
	

	V->BreakState = Level;
	auto J = V->JumpTable;
	
//#if VMDEBUG
//	uint64 Protect = (uint64)((void*)J);
//	uint64 Page = sysconf(_SC_PAGESIZE);
//	Protect = Protect &~ (Page-1);
//	int Err = mprotect((void*)Protect, Page, PROT_READ|PROT_WRITE);
//#endif
	
	if (Level <= 1) {
		memcpy(J, V->OriginalJumpTable, 256*sizeof(void*));		
	} else {
		void* Break = J[512+(Level>2)];
		for_(256) {
			J[i] = Break;
		}
	}

//#if VMDEBUG // protect Jump-table from damage.
//	Err = mprotect((void*)Protect, Page, PROT_READ);
//#endif
	V->DebugLock = false;
	
	return Rz;
}


void JB_ASM_LinkPico (CakeVM* V, PicoComms* P, PicoActionFn Fn) {
	V->Pico.Action = Fn;
	PicoSetAction(P, &(V->Pico));
}
 
 
#define EROR HALT
ivec4* __CAKE_VM__ (CakeVM& vm, ASM* Code, CakeRegister* r) { // __cakevm__, __cakerun__, cake_run, vm_run, run_vm, vmstart, startvm
	{
		static void * const GlobalJumpTable[] = { // one less reg used
			#include "InstructionList.h"
			&&TRYBREAK,
			&&ALWAYSBREAK,
		};
		if_rare (!Code) {
			vm.OriginalJumpTable = &GlobalJumpTable[0];
			memcpy(vm.JumpTable,     GlobalJumpTable, sizeof(void*)     * 256);
			memcpy(vm.JumpTable+256, GlobalJumpTable, sizeof(GlobalJumpTable));
			return 0;
		}
	}
  
    RegVar(JumpTable, r22) = &vm.JumpTable[0];
	uint Op = *Code++;									// spelled out for debug

	// // // // //  START VM  // // // // // 
	goto *JumpTable[Op>>24];
	#include "Instructions.i"
	EXIT:;
	return &vm.Registers[2].Ivec;
	
	ALWAYSBREAK:;										// Assume was in debug mode
	++(Code[CakeCodeMax-1]);
	goto BREAK;

	
	TRYBREAK:; {
		#if VMDEBUG
			if (JB_ASM_Index(&vm, Code-1) < 0) {
				int64 Where = JB_ASM_IndexSub(&vm, Code-1);
				printf("Code: %lli,  Op: %u (%u)\n", Where, Op>>24, Op);
				debugger; // RET is returning to the wrong place?
			}
		#endif
		auto BreakValue = ++(Code[CakeCodeMax-1]);
		((CakeStack*)(r))[-1].Code = Code-1;		// save for crash-debug
		if_usual (!(BreakValue & 0x40000000))
			goto *JumpTable[256+(Op>>24)];			// Resume
		if_rare (!(BreakValue<<2)) {				// Accidental trap from 2GB loop.
			Code[CakeCodeMax-1] = BreakValue-0x20000001; // Reset to a big number 
			if (!(vm.VFlags & VM_TrapTooFar))
				goto *JumpTable[256+(Op>>24)];		// Resume
		}
	}
	
	BREAK:;	{										// The actual breakpoint
		int64 Value = JB_ASM_Debug(&vm, Code-1, r);
		if_rare (Value) {
			if (Value >= 256) return 0;				// Should we set an error in the VM?
			if (Value >= 0)   exit((int)Value);
						
			Code += Value;							// Jump back? I guess so?
			if (Code < VMCodePtr(&vm))
				Code -= Value;						// Debugger jumped out of range!!
			  else 
				Op = *Code++;
		}
	}
	
	goto *JumpTable[256+(Op>>24)];					// Resume
}



void JB_ASM_FillTable (CakeVM* vm,  byte* LibGlobs,  byte* PackGlobs,  void** CppFuncs) {
	// cake uses this... Should I sync this up a bit better?
	vm->LibGlobs = LibGlobs;
	vm->PackGlobs = PackGlobs;
	vm->CppFuncs = (Fn0*)CppFuncs;
}


void** JB_ASM_InitTable (CakeVM* vm, int FuncCount, int GlobBytes) {
	// the compiler uses this
	if (vm->CppFuncs)
		return (void**)(vm->CppFuncs);
	int FuncBytes = sizeof(void*) * FuncCount;
	auto Result = (byte*)JB_Realloc(nil, FuncBytes + GlobBytes + 8);
	if (!Result) return 0;

	((int64*)(Result + GlobBytes))[0] = 0x12345789ABCDEFED; // sentinel
	vm->PackGlobs = Result;
	vm->CppFuncs = (Fn0*)(Result + GlobBytes + 8);
	return (void**)(vm->CppFuncs);
}


ASM* JB_ASM_Code (CakeVM* V, bool Protect) {
	ASM* Code = VMCodePtr(V);
	int F = V->VFlags;
	int CanWrite = PROT_WRITE*(!Protect);
	if (CanWrite  !=  (F&PROT_WRITE)) {
		int Err = mprotect(Code, CakeCodeMax*4, PROT_READ|CanWrite);
		if (Err) {
			V->CakeFail = errno; // JB_ErrorHandleFileC is too aggressive for this
			return Code;
		}
		F = (F & ~PROT_WRITE) | CanWrite;
		V->VFlags = F;
	}
	return Code;
}


int64 JB_ASM_NoBreak (CakeVM* VM, CakeStack* R, int Code, uint Break) {
	return 0;
}


CakeVM* JB_ASM__VM (int Flags) {				// 256K is around 1600 ~fns deep.
	if (JB_GlobalVM) return JB_GlobalVM;
	
	int AllocSize = CakeStackSize + CakeCodeMax*4*2 + CakeStackObjSize;
	Flags |= PROT_READ | PROT_WRITE;
	auto V = (CakeVM*)aligned_alloc(AllocSize, AllocSize);
	JB_GlobalVM = V;							// hopefully I won't run two VMs...
	if (!V) {
		JB_ErrorHandleFileC(nil, 0, "Allocating CakeVM");
		return 0;
	}
	
	JB_memzero(V, AllocSize);
	V->BreakState = 1;
	V->__VIEW__ = JB_ASM_NoBreak;
	V->VFlags = Flags;
    V->Pico.Upon = V;
    V->AllocBase = (byte*)JB_Shift(V,AllocSize-CakeStackObjSize);
	VMCodePtr(V)[CakeCodeMax-1] = VMHexFinalReturn;
	VMCodePtr(V)[-1] = VMHexEndStack;
	__CAKE_VM__(*V, nil, nil);
	return V;
}

 
VMOpt ivec4* ASM_Run_ (CakeVM* V, int CodeIndex) {
	// re-entrant code called via JB_ASM_CallBack
	auto Base = (CakeStack*)(&V->Registers[0]);
	auto Code = JB_ASM_Code(V, true);
	Base[0].Code = Code + CakeCodeMax - 1; // after code
	Code += CodeIndex;
	Base[2].Code = Code;
	for (int i = 1; i <= 2; i++) {
		Base->Down = i-1;
		Base->StackFlags = 0xBA;
		Base->Proposed = 0;
		Base->Depth = i;
		Base->Up = 2-i;
		Base[1] = {};
		Base += 2;
	}
	
	StackSanity(V,0);
	auto rz = __CAKE_VM__(*V, Code, V->Registers + 3);
	StackSanity(V,0);
	return rz;
}



static ivec4* CakeCrashed (CakeVM* V, int Error, ASM* Code, CakeStack* Stack) {
	// int Where = JB_ASM_Index(V, Code);
														CakeCrashCode = 7;
	if (!Error) Error = errno;

	char ErrorBuff[40];
	const char* ErrStr = "Run CakeVM";
	if (Stack) {
														CakeCrashCode = 6;
		int Depth = Stack->Depth;
		snprintf(ErrorBuff, sizeof(ErrorBuff), "StackOverFlow: Stack is %i deep", Depth);
		ErrStr = ErrorBuff;
														CakeCrashCode = 5;
		Stack->Code = Code;
	} else {
		Stack = GetMaxStack(V);
	}
	
	V->CakeFail = Error;
	JB_ErrorHandleFileC(nil, Error, ErrStr);			CakeCrashCode = 4;
	(V->__VIEW__)(V, Stack, Error, 0);					CakeCrashCode = 3;
//	V->Registers[2] = {.Int = Error};
//	We don't want to come back again... One crash is enough!
	
	return 0;
}




static void CakeCrashSignal (int sig) {
	int C = CakeCrashCode;
	if (C) { // again?
		if (CakeCrashCode < 64) {
			CakeCrashCode = 64;
			fprintf(stderr, "Crashed inside crash handler, at point: %i\n", C);
		}
		exit(sig|128);
	}
  	CakeCrashed(JB_GlobalVM, sig|128, 0, 0);
}


ivec4* JB_ASM_Run (CakeVM* V, int Code) {
	if (CakeCrashCode)	// Already crashed. assume memory is corrupt and don't retry.
		return 0;		// I literally have no code that needs to continue after a crash.
		
	static_assert((sizeof(CakeRegister) == sizeof(CakeStack)), "sizeof type");

	auto OldSeg = signal(SIGSEGV, CakeCrashSignal);
	auto OldBus = signal(SIGBUS,  CakeCrashSignal);

	ivec4* Reg = ASM_Run_(V, Code);
	signal(SIGSEGV, OldSeg);
	signal(SIGBUS, OldBus);

	return Reg;
}



ivec4* 	JB_ASM_CallBack (CakeVM* V, ASM* Code) {
	StackSanity(V,0);
	auto S = V->ActiveStack;
	int U = S->Proposed;
#if DEBUG
	if (U <= 1)
		debugger;
#endif
	auto P = S + U;

	U--;
	S->Up = U;
	P->Down = U;
	P->Depth = S->Depth+1;
	P->StackFlags = 1;
	P->Up = 0;
	
	P->Code = Code;
	P[1] = {};
	StackSanity(V, P);
	auto R = __CAKE_VM__(*V, Code, (CakeRegister*)(P+1));
	// R should be equal to NewStack.
	StackSanity(V,0);
	return R;
}



static JB_Class*	CakeClass;
static void**		CakeVirtuals;

bool JB_Cake__Prepare (int N, int B) {
	// if its small enough...   we could put this into the stack area.
	// needs a little rework... but could make things faster!
	// lets say 128K or less.   Otherwise, we allocate.
	N *= sizeof(JB_Class);
	B *= sizeof(void*);
	byte* Data = (byte*)JB_Realloc(nil, N + B + 8);
	if (!Data) return false;
	CakeClass = (JB_Class*)Data;
	CakeVirtuals = (void**)(Data + N + 8);
	return true;
}

void** JB_Cake_Virtuals(JB_Class* C) {
	return (void**)C->Virtuals;
}

JB_Class* JB_Cake__Class(const char* Name, int Size, JB_Class* Parent, int VCount) {
	auto Cls = CakeClass;
	CakeClass = Cls + 1;
	auto V = CakeVirtuals;
	CakeVirtuals = V + VCount;
	JB_ClassInitReal(*Cls, Name, Size, Parent, (JBObject_Behaviour*)V);
	return Cls;
}




#else

					// Stubs //

ivec4*	JB_ASM_Registers	(CakeVM* V, bool Clear)					{return 0;}
uint*	JB_ASM_SetDebug		(CakeVM* V, int Level)					{return 0;}
int		JB_ASM_Index		(CakeVM* V, u32* Code)					{return 0;}
void	JB_ASM_FillTable	(CakeVM* V, byte*, byte*, void**)		{}
void**	JB_ASM_InitTable	(CakeVM* V, int, int)					{return 0;}
u32*	JB_ASM_Code			(CakeVM* V, bool Protect)				{return 0;}
CakeVM* JB_ASM__VM			(int Flags)								{return 0;}
ivec4*	JB_ASM_Run			(CakeVM* V, int CodeIndex)				{return 0;}
void JB_ASM_LinkPico		(CakeVM* V, PicoComms* P, PicoActionFn Fn) {}

#endif // __vm__
} // extern c
