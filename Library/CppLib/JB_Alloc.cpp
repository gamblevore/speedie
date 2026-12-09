
// Copyright, Theodore H. Smith 2019.
// Released under jeebox-licence http://jeebox.org/licence.txt

// todo
// * Use JB_List for world/super/block!		 // makes code simpler!
// * Can just do block = JB_RT_Next2(block); // goes up and down if hits end
// 												easy way to list all blocks in the world!


#include "JB_Alloc.h"
#include "JB_Linkage.h"

#include <setjmp.h>
#include <sys/mman.h>



#define kBlockSize          13  // 8K!
#define kSuperSize			20

struct JB_SuperBlock {
    uint                    ID;
    uint                    BlocksActive;
    JB_SuperBlock*          Next;
    JB_SuperBlock*          Prev;
    JB_AllocationBlock*		FirstBlock;
    JB_FreeObject*          StartObj;   // can be removed, calculate isntead
};


extern "C" {

jmp_buf 		JB_MemFailJump;
JB_MemoryWorld	MemoryManager;


extern const char* CrashPoint;
#if 0
void CP (const char* x) {
	CrashPoint = x;
}
#else
	#define CP(x) 
#endif

inline void failed(const char* c) {
#if DEBUG
	printf("jbmem error: %s\n", c);
#endif
	debugger;
}

struct JB_FreeObject {
	union { // ughweneedit
		int				FakeRefCount; // 
		JB_FreeObject*	Next;
	}; 
};


struct MemStats {
    int Objs;
    int Blocks;
};


void JB_Layer_Destructor( JB_MemoryLayer* self );


////////////////////////////////////////////////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////////////////////////////////////////////////

static bool IsDummy( const JB_AllocationBlock* Block ) {
    JB_AllocationBlock* OwnersDummy = (JB_AllocationBlock*)(&Block->Owner->Dummy);
    return OwnersDummy == Block;
}
static fpDestructor GetDestructor_(JB_AllocationBlock* B) {
	return (fpDestructor)(B->Virtuals->__destructor__);
}


inline JB_AllocationBlock* StartBlock_(JB_SuperBlock* NewSuper) {
	return (JB_AllocationBlock*)(((IntPtr)NewSuper | ((1<<kBlockSize)-1)) &~ (sizeof(JB_AllocationBlock)-1));
}


inline JB_AllocationBlock* EndBlock_(JB_SuperBlock* Block) {
	return (JB_AllocationBlock*)JB_Shift(Block, 1<<kSuperSize);
}

inline JB_SuperBlock* Super_ (JB_AllocationBlock* Block) {
//	auto b = (JB_SuperBlock*)(((IntPtr)Block) &~ ((1ull<<kSuperSize)-1ull));
//	return b;
//	void JB_App__Crash(int64* x);
//	if (b != Block->Super)  // I think the difference, is about dummyblocks? annoying huh.
//		JB_App__Crash(0);	// either I remove dummyblocks... or keep this. Not sure really.
							// we start with dummyblocks and they did not fail.
							// because we check if its a dummyblock in GetNewBlock()
							// either way, its crashing in GetNewBlock.
							// using my CrashPoint technique didnt solve it.
							// I need to be able to step in.
	return Block->Super;
}


inline JB_AllocationBlock* ObjBlock_ (void* Obj) {
    IntPtr Addr = (IntPtr)Obj | ((1<<kBlockSize)-1);
    Addr = Addr &~ (sizeof(JB_AllocationBlock)-1);
    return (JB_AllocationBlock*)Addr;
}


char* BlockStart_ (JB_AllocationBlock* B) {
	return (char*)(((IntPtr)B) &~ ((1<<kBlockSize)-1));
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////


static JBObject_Behaviour DummyFuncTable = {};
static JB_Class* AllClasses;
static int DM = 0;


static bool MiniCompare (const char* s, const char* find) {
	while (auto c = *find++)
		if (*s++ != c)
			return false;
	return true;
}

void JB_ClassInitReal (JB_Class& Cls, const char* Name, int Size, JB_Class* Parent, JBObject_Behaviour* Table) {
	
	Cls.RefCount = 1024;
	if (MiniCompare(Name, "JB_"))
		Name += 3;
    Cls.Name = Name;
    Cls.Parent = Parent;
    
    if (!Table) //
		Table = &DummyFuncTable;
	if (!Table->__destructor__)
		Table->__destructor__ = (const void*)JB_Obj_Destructor;
	
    Cls.Virtuals = Table;
    Cls.DefaultBlock = (JB_AllocationBlock*)(&Cls.Memory.Dummy);
    Cls.Memory.RefCount = 1024;
    Cls.Memory.Class = &Cls;
    Cls.Memory.Dummy.Owner = &Cls.Memory;
    Cls.Memory.CurrBlock = (JB_AllocationBlock*)(&Cls.Memory.Dummy);
    Cls.Memory.IsActive = true;
    if (Size < sizeof(JB_FreeObject)) Size = sizeof(JB_FreeObject); 
    Cls.Size = Size;
    
    if (Parent) {
        Parent->HasSubClasses = true;
		Cls.ClassDepth = Parent->ClassDepth + 1; 
    }
    
    Cls.NextClass = AllClasses;
    AllClasses = &Cls;
}


MemStats JB_MemoryStats (JB_MemoryWorld* World, bool CountObjs, u16 Mark) {
    JB_SuperBlock* First = World->CurrSuper;			// issue?
    JB_SuperBlock* Super = First;						// issue?
    if (!Super)
		return {};
    MemStats Result = {};
    
	u16 ActualMark = Mark &~ 0xf000;
	bool IsCheck   = Mark & 0xf000;
    do {
        Result.Blocks += (Super->BlocksActive);
        
        if (CountObjs) {
            JB_AllocationBlock* Start = StartBlock_(Super);
            JB_AllocationBlock* Finish = EndBlock_(Super);

            do {
                int C = Start->ObjCount + Start->HiddenObjCount;
                Result.Objs += C;
                Start = JB_Shift(Start, 1 << kBlockSize);
            } while (Start < Finish);
        }

        Super = Super->Next;
    } while (Super != First);
	
    return Result;
}


void BlockIsFreeMark (JB_Object* self) {};

u64 JB_MemCount () {
    return (u64)( JB_MemoryStats(&MemoryManager, false, 0).Blocks ) << kBlockSize;
}

JBObject_Behaviour BlockIsFreeTable = {(void*)BlockIsFreeMark, 0};

#if !JBTestSanityOK
	#define TestMemory_(x)
	#define SanityOfInUse(a,b)
	#define SanityOfFree(a)
	static void Sanity(JB_AllocationBlock* B, bool HasBeenSetup = true) {}
	#define ObjInBlock(a,b)
#else
	JB_FreeObject* ObjInBlock (JB_FreeObject* Obj, JB_AllocationBlock* B) {
		char* S = BlockStart_(B);
		char* ObjEnd = ((char*)Obj) + B->ObjSize;
		if ((char*)Obj < S  or  ObjEnd > (char*)B) {
			if (Obj==B->FirstFree) {
				failed("corrupt block first free");
			} else {
				failed("corrupt freeobj next chain");
			}
		}
		if (((IntPtr)(Obj->Next)) & 3)
			failed("corrupt freeobj next ptr");
		return Obj->Next;
	}
	
	void AllocBlock_Debug (JB_AllocationBlock* B) {
		JB_FreeObject* Obj = B->FirstFree;
		while (Obj) {
			Obj = ObjInBlock(Obj, B);
		};
	}

	static bool BlockIsFree_ (JB_AllocationBlock* B) {
		return (GetDestructor_(B) == BlockIsFreeMark);
	}


	void TestMemory_ (JB_AllocationBlock* B) {
		if (!B or IsDummy(B))
			return;

		JB_AllocationBlock* N = B->NextBlock;
		JB_AllocationBlock* P = B->PrevBlock;
		if (N) {
			if (IsDummy(N))
				failed("isdummy");
			if (BlockIsFree_(N) != BlockIsFree_(B))
				failed("freeblock");
		}
		if (P) {
			if (IsDummy(P))
				failed("isdummy2");
			if (BlockIsFree_(P) != BlockIsFree_(B))
				failed("freeblock2");
		}
		
		AllocBlock_Debug(B);
		
		
		if (auto W = B->Owner; W) {
			auto Cls = W->Class;
			if (Cls and Cls->DefaultBlock == B) {
				return;
			}
		}
		
		
		JB_FreeObject* O = B->FirstFree;
		if (!O) return;
		auto Curr = Super_(B);
		if (O < Curr->StartObj)
			return failed("startobj");
		if (O >= (JB_FreeObject*)EndBlock_(Curr))
			return failed("blockend");

		int i = 0;
		while (O) {
			O = O->Next; // check for memory corruption
			i++;
			if (i >= (1<<kBlockSize)>>2)
				return failed("corrupt1");
		}
	}

	static bool IsBadFree_ (JB_AllocationBlock* Curr) {
		if (Curr->PrevBlock) {
			failed("corrupt2");
			return true;
		}
		JB_AllocationBlock* N = Curr->NextBlock;
		if (N == Curr) {
			failed("corrupt3");
			return true;
		}
		fpDestructor D = GetDestructor_(Curr);
		if (D != BlockIsFreeMark) {
			failed("corrupt4");
			return true;
		}
		return false;
	}


	static int CanFollow2_ ( JB_AllocationBlock* First, bool Forward ) { 
		// try to follow the links... until we find the end!
		int Count = 0; // max...
		JB_AllocationBlock* Curr = First;
		do {
			fpDestructor D = GetDestructor_(Curr);
			if (D == BlockIsFreeMark) {
				failed("corrupt5");
				return -1;
			}
			Count++;
			if (Forward) {
				Curr = Curr->NextBlock;
			} else {
				Curr = Curr->PrevBlock;
			}
			if (!Curr) {
				failed("corrupt6");
				return -2;
			}
			if (Count > 10000) {
				failed("corrupt7");
				return -3;
			}
		} while (Curr != First);
		return Count;
	}


	static bool IsBadInUse_ (JB_AllocationBlock* Curr) {
		TestMemory_(Curr);
		int A = CanFollow2_(Curr, true);
		int B = CanFollow2_(Curr, false);
		if (A != B) {
			failed("corrupt8");
		}
		return false;
	}


	static void SanityOfInUse (JB_SuperBlock* Sup, JB_MemoryWorld* World) {
		JB_AllocationBlock* Curr = StartBlock_(Sup);
		JB_AllocationBlock* Finish = EndBlock_(Sup);
		while (Curr < Finish) {
			if (GetDestructor_(Curr) != BlockIsFreeMark) {
				IsBadInUse_(Curr);
			} else {
				TestMemory_(Curr);
			}
			Curr = JB_Shift( Curr, 1 << kBlockSize );
		}
	}


	static void SanityOfFree (JB_SuperBlock* Sup) {
		JB_AllocationBlock* F = Sup->FirstBlock;
		JB_AllocationBlock* Curr = F;
		while (Curr) {
			if (GetDestructor_(Curr) != BlockIsFreeMark) {
				failed("corrupt9");
			}
			IsBadFree_(Curr);
			Curr = Curr->NextBlock;
		}
	}


	static void Sanity (JB_AllocationBlock* B, bool HasBeenSetup = true) {
		if (B) {
			if (HasBeenSetup and !IsDummy(B) and !B->DebugMark)
				0; // debugger; // /????? // why is this happening?
			TestMemory_(B);
		}
	}
#endif


////////////////////////////////////////////////////////////////////////////////////////////////////////////

JB_MemoryLayer* JB_Layer_Constructor ( JB_MemoryLayer* self, JB_Class* Cls, JB_Object* Obj ) {
	JB_New2(JB_MemoryLayer);
    JB_Zero(self);
    self->Class = Cls;
    self->CurrBlock = (JB_AllocationBlock*)&(self->Dummy);
    self->Dummy.Owner = self;
    JB_SetRef(self->Obj, Obj);
    return self;
}


void JB_Layer_Use ( JB_MemoryLayer* Layer ) {
    // shouldn't we incr the layer? or not?
    if (Layer->IsActive) { // save time...
        return;
    }
    JB_Class* Cls = Layer->Class;
    JB_AllocationBlock* ClsBlock = Cls->DefaultBlock;
    ClsBlock->Owner->IsActive = false;
    Cls->DefaultBlock = Layer->CurrBlock; // swap first...
    Layer->IsActive = true;
    /// we are putting into the class, but why compare something to self and why incr or decr?
	// I guess we don't want the memorylayer to disapear while being used... thats all? 
	// but we didn't replace the owner... so whats to stop it being decrd multiple times?
    if (ClsBlock->Owner != Layer) {
        JB_Incr_((JB_Object*)Layer);
        JB_Decr(ClsBlock->Owner);
    }
    TestMemory_(Cls->DefaultBlock);
}


void JB_Mem__Unmark ( ) {
	JB_MemoryStats(&MemoryManager, true, 1234|0xf000);
	JB_MemoryStats(&MemoryManager, true, 0);
}


void JB_Mem__Mark ( ) {
	JB_MemoryStats(&MemoryManager, true, 1234);
}


void JB_Layer_Destructor ( JB_MemoryLayer* self ) {
    if (auto S = self->SpareBlock; S)
        S->Owner = 0;
    if (auto B = self->CurrBlock; !IsDummy(B))
        B->Owner = 0;
    
    JB_SetRef( self->Obj, 0 );
    JB_SetRef( self->Obj2, 0 );
    JB_Obj_Destructor(self);
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////


///   ///   ///   ///   ///   ///   ///   ///   ///   ///   ///   ///   ///   ///   ///   ///   ///   ///   ///   ///   



void JB_Helper_PutBefore (JB_RingList* Self, JB_RingList* Before) {
	JB_RingList* P = Self->Prev;
	Self->Prev = Before;
	P->Next = Before;
	Before->Prev = P;
	Before->Next = Self;
}



void JB_Helper_Unlink (JB_RingList* Curr) {
    JB_RingList* N = Curr->Next;
    JB_RingList* P = Curr->Prev;
    N->Prev = P;
    P->Next = N;
    Curr->Next = Curr;
    Curr->Prev = Curr;
}



  ///////////////////////////////////////////////////////////////////////////////////////////////
  ///////////////////////////////////////////////////////////////////////////////////////////////

JB_MemoryLayer* JB_Class_Layer ( JB_Class* Cls ) {
    return Cls->DefaultBlock->Owner;
}

JB_MemoryLayer* JB_Class_CurrLayer ( JB_Class* Cls ) {
    return JB_Class_Layer(Cls);
}


JB_MemoryLayer* JB_Class_DefaultLayer ( JB_Class* Cls ) {
    return &Cls->Memory;
}


JB_MemoryLayer* JB_Obj_Layer ( JB_Object* Obj ) {
    if (Obj) {
        JB_AllocationBlock* Block = ObjBlock_(Obj);
        return Block->Owner;
    }
    return 0;
}


uint JB_Obj_ID ( JB_Object* Obj ) {
	if (Obj) {
		JB_AllocationBlock* Block = ObjBlock_(Obj);
		require(((IntPtr)Block) >= 128*1024);
		uint SuperID = Super_(Block)->ID;
		IntPtr Offset = ((IntPtr)Obj) - ((IntPtr)(Super_(Block)));
		return (SuperID << kSuperSize) + (uint)(Offset >> 3);// min objectsize = 8. So we can lose 3 bits
													// SuperID is also different. Need to increase it so it won't collide.
	}
	return 0;
}


JB_Class* JB_Obj_Class (JB_Object* Obj) {
	auto L = ObjBlock_(Obj);
	return L->Owner->Class;
}

  

void** JB_Obj_ClassBehaviours (JB_Object* Obj) {
    auto Block = ObjBlock_(Obj);
    return (void**)(Block->Virtuals);
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////////////////////////////////////////////////



static void SetCurrBlock_ ( JB_MemoryLayer* Mem, JB_AllocationBlock* NewBlock ) {
Sanity(NewBlock);
    JB_Class* Cls = Mem->Class;
    if (Cls and (Cls->DefaultBlock == Mem->CurrBlock)) {
        // class is using this JB_MemoryLayer...
        Cls->DefaultBlock = NewBlock;
        TestMemory_(NewBlock); // sigh... test memory
    }
    
    Mem->CurrBlock = NewBlock;
}


bool JB_DebugAllMemory (bool b)  {
	bool* where = &(MemoryManager.DoTotalMemoryTest);
	bool old = *where;
	*where = b;
	return old;
}


void JB_MemoryAccessError (int sig) {
	longjmp(JB_MemFailJump, sig|128);
}



static int TestMemory (volatile byte* B, int N, int Mode) {
#if DEBUG // to make Cake easier to test for in xcode.
	auto B2 = (uint64)B;
	if (B2 < 1ull<<32)
		return EFAULT;
	if (B2<<15>>15  >  ((~0ull)<<16>>16 ))
		return EFAULT;
#endif
	int C = 0;

	for (int i = 0; i < N; i++)
		C ^= B[i];

	if (Mode & 2) {
		for (int i = 0; i < N; i++)
			B[i] ^= Mode;
		for (int i = 0; i < N; i++)
			B[i] ^= Mode;		// restore
	}
	
	MemoryManager.MemFailKeeper = C;			// stop optimiser
	return nil;
}


static int ObjIsValid (JB_Object* Obj) {
	auto Block = ObjBlock_(Obj);
	int Count = Block->ObjCount + Block->HiddenObjCount;
	if (Count <= 0)
		return 1010;

	if (!Block->NextBlock or !Block->PrevBlock)
		return 1020;

	auto Class = Block->Owner->Class;
	if (!Class)
		return 1030;
	auto Name = Class->Name;
	if (!Name)
		return 1035;
	
	auto NameLen = strnlen(Name, 72);
	if (NameLen >= 72 or NameLen <= 0)
		return 1037;
	
	int Size = Block->ObjSize;
	if (Size < 4 or Size >= 4096)
		return 1040; // obj size invalid

	int TotalSize = Size*Count;
	const int AllowedTotal = (int)((1<<kBlockSize)-sizeof(JB_AllocationBlock));
	if (TotalSize > AllowedTotal)
		return 1050; // block itself is invalid
	
	if (Size > AllowedTotal)
		return 1060;

	return TestMemory((byte*)Obj, Size, 0);
}


int JB_TestMemory (void* B, int N, int Mode) {
	if (!B or !N) return -1;

	auto OldSeg = signal(SIGSEGV, JB_MemoryAccessError);
	auto OldBus = signal(SIGBUS, JB_MemoryAccessError);
	int Err = setjmp(JB_MemFailJump);
	if (!Err)
		Err =  (N < 0)  ?  ObjIsValid((JB_Object*)B)  :  TestMemory((byte*)B, N, Mode);
	signal(SIGSEGV, OldSeg);
	signal(SIGBUS, OldBus);
	return Err;
}


bool JB_TotalSanity (bool Force) {
	auto W = &MemoryManager;
	if (!Force and !W->DoTotalMemoryTest)
		return true;
	auto cls = AllClasses;
	while (cls) {
		TestMemory_(cls->DefaultBlock);
		cls = cls->NextClass;
	}
	auto S = W->CurrSuper;
	auto F = S;
	do {
		SanityOfInUse(S, W);
		SanityOfFree(S);
		S = S->Next;
	} while (S != F);
	
	return true;
}



static JB_FreeObject* LinkIn_ (JB_MemoryLayer* Mem, JB_AllocationBlock* NewBlock) {
	Sanity(NewBlock);
	
// Call this when returning the first item from a newly allocated block.
	CP("G1");
    SetCurrBlock_( Mem, NewBlock );
	CP("G2");
    Mem->RefCount+=1<<JB_RefCountShift;
    JB_FreeObject* First = NewBlock->FirstFree;
    NewBlock->FirstFree = First->Next;
    NewBlock->ObjCount++;
	Sanity(NewBlock);
	CP("G3");
	
    return First;
}


static JB_AllocationBlock* LinkInSuper_ (JB_MemoryWorld* World, JB_SuperBlock* Super) {
	Super->BlocksActive++;
	World->CurrSuper = Super; // issue?
	World->SupersActive++;
    JB_AllocationBlock* First = Super->FirstBlock;
Sanity(First, false);
Sanity(First->NextBlock, false);
    Super->FirstBlock = First->NextBlock;
    First->NextBlock = 0;
    return First;
}



// write the JB_AllocationBlocks... at the end.
inline void SetupSuper_ (JB_SuperBlock* Super, JB_MemoryWorld* W) {
    JB_AllocationBlock* Curr = StartBlock_( Super );
    JB_AllocationBlock* End =  EndBlock_( Super );
    const int Size = 1 << kBlockSize;

    Super->FirstBlock = Curr;

    while (Curr < End) {
        JB_AllocationBlock* Next = JB_Shift(Curr, Size);
        Curr->Super = Super;
        Curr->Virtuals = &BlockIsFreeTable;
        Curr->Owner = 0; // for clearing
        Curr->NextBlock = Next;
        Curr = Next;
    }
    Curr = JB_Shift(Curr, -Size);
    Curr->NextBlock = 0;
}


static void InitObjectsInBlock_ (JB_MemoryLayer* Mem, JB_AllocationBlock* NewBlock, JB_MemoryWorld* W, int Size) {
	CP("I1");
	NewBlock->ObjSize = Size;
    auto oof = NewBlock->Owner;
    int BS = kBlockSize;
    int BlockBits = (1 << BS) - 1;
    JB_FreeObject* Curr = (JB_FreeObject*)(((IntPtr)NewBlock) &~ BlockBits);
    NewBlock->FirstFree = Curr; // for LinkIn_
//	if (Mem->BoostMode) {
//		return;
//	}

	CP("I2");
    JB_FreeObject* TrueFirst = Super_(NewBlock)->StartObj;
    if (Curr < TrueFirst) {
        Curr = TrueFirst;
    }
    
	CP("I3");
    JB_FreeObject* End = (JB_FreeObject*)NewBlock;
    dbgexpect(Curr < End);
    
    NewBlock->FirstFree = Curr; // for LinkIn_
	
	JB_FreeObject* NextStart = JB_Shift(Curr, Size);
    while (Curr) {
		JB_FreeObject* NextEnd = JB_Shift(NextStart, Size);
		if (NextEnd >= End) {
			if (NextEnd == End) {
				NextEnd = 0;
			} else {
				NextStart = 0;
			}
		}
		CP("I4");
        Curr->Next = NextStart;
        Curr = NextStart;
        NextStart = NextEnd;
		CP("I5");
    }

	if (oof != NewBlock->Owner) failed("corrupt12");
	CP("I6");
}


static int FindClassDepth (JB_Class* C) { 
	int n = 1;
	while (C) {
		C = C->Parent;
		n++;
	}
	return n;
}


static JB_FreeObject* BlockSetup_ ( JB_MemoryLayer* Mem, JB_AllocationBlock* NewBlock, JB_MemoryWorld* World ) {
	CP("J1");
    if (!NewBlock)
        return 0;
	
	NewBlock->DebugMark = ++DM;
    Sanity(NewBlock);
    JB_Class* Class = Mem->Class;
    NewBlock->Virtuals = Class->Virtuals; // faster vfuncs
    NewBlock->Owner = Mem;
	CP("J2");

	int Size = Class->Size;
	CP("J21");
    if (NewBlock->ObjSize != Size) {
		CP("J22");
		InitObjectsInBlock_( Mem, NewBlock, World, Size );
		CP("J23");
	}
	
	CP("J3");
    NewBlock->PrevBlock = NewBlock;
    NewBlock->NextBlock = NewBlock;
    
	CP("J4");
    return LinkIn_(Mem, NewBlock);
}




// SuperBlocks
// JB_MemoryLayer
// JB_AllocationBlocks
// Objects


extern "C" int64 JB_ErrorHandleC (const char* Desc, bool CanFreeDesc);



byte* JB_Mem__mmap (uint64 Request) {
    byte* Addr = (byte*)mmap(0, Request, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

    if (Addr != MAP_FAILED)
		return Addr;
	
	JB_OutOfMainMemory(Request);
	return 0; // oof;
}


static JB_SuperBlock* Super_calloc (JB_MemoryWorld* World) {
    int N = 1 << kSuperSize;
    int Align = (1 << kBlockSize);
    while (N >= Align*4) {
		JB_SuperBlock* bla = (JB_SuperBlock*)aligned_alloc(Align, N);
        if (bla) {
            memset(bla, 0, N);
            return bla;
        }
        N -= Align;
    }
    
    JB_OutOfMainMemory(N);
    return 0;
}


static void SuperFree_ (JB_SuperBlock* Super) {
    MemoryManager.SupersActive--;
    free(Super);
}


static JB_AllocationBlock* NewSuperBlock_ (JB_MemoryLayer* Mem, JB_MemoryWorld* World) {
    JB_SuperBlock* Super = Super_calloc(World);
    require(Super);
    
    Super->ID = World->SupersMade++;

// could be improved. by making the first block always unused, so we know
// each block starts from where its meant to start. maybe increase the superblock size
// to make this less wasteful
//    const int BlockSize = 1 << kBlockSize;

    JB_FreeObject* FirstWriteable = (JB_FreeObject*)JB_Shift(Super, sizeof(JB_SuperBlock));
    
    const int Alignment = 16;
    IntPtr Extra = (IntPtr)(FirstWriteable) & (Alignment - 1);
    if (Extra) {
        FirstWriteable = (JB_FreeObject*)JB_Shift(FirstWriteable, Alignment - Extra);
    }

    Super->StartObj = FirstWriteable;

	if (World->CurrSuper) {
		JB_Helper_PutBefore((JB_RingList*)(World->CurrSuper), (JB_RingList*)Super);
    } else {
		Super->Prev = Super;
		Super->Next = Super;
    }
    SetupSuper_( Super, World );
	Super->BlocksActive++;
	World->CurrSuper = Super; // issue?
	World->SupersActive++;
    JB_AllocationBlock* First = Super->FirstBlock;
Sanity(First, false);
Sanity(First->NextBlock, false);
    Super->FirstBlock = First->NextBlock;
    First->NextBlock = 0;
    return First;
}


static JB_AllocationBlock* FindAllocBlock_ (JB_MemoryWorld* World) {
    JB_SuperBlock* First = World->CurrSuper;
    if (!First) {
        return 0;
    }
    JB_SuperBlock* Sup = First;
    
    do {
        JB_AllocationBlock* Item = Sup->FirstBlock;
        if (Item) {
            Sanity(Item, false);
            if (Sup == World->SpareSuper) {
                World->SpareSuper = 0;
            }
            World->CurrSuper = Sup;
            Sup->BlocksActive++;
            Sup->FirstBlock = Item->NextBlock;
            Item->NextBlock = 0;
//            if (Super_(Item)!=Sup) {
//				debugger; // well that wasnt the problem. no idea really. give up for now.
//			}
            return Item;
        }
        
        Sup = Sup->Next;
    } while (First != Sup);

    return 0;
}


static JB_AllocationBlock* ReturnSpareHidden_ (JB_AllocationBlock* CurrBlock) {
    JB_AllocationBlock* NextBlock = CurrBlock->NextBlock;
    if (NextBlock != CurrBlock) {
    // Use next... Can't remember why i did this. Must have been a pretty good reason.
    // Perhaps... To save memory? I'm not exactly sure what is linked where and why, though.
    // The Next/Prev links seem only well-defined for free-blocks. And yet this works
    // so it must be partially defined at least?
	
        JB_Helper_Unlink((JB_RingList*)CurrBlock);
        return NextBlock;
    }
    return 0;
}


static JB_AllocationBlock* ReturnSpare_ (JB_MemoryLayer* Mem) {
// Allocate a "NewBlock" by just re-using the spareblock as the currentblock...
    
	CP("F1");
    if (auto NewBlock = ReturnSpareHidden_( Mem->CurrBlock ); NewBlock) {
        return NewBlock;
    }

	CP("F2");
    JB_AllocationBlock* NewBlock = Mem->SpareBlock;
    Sanity(NewBlock);
    if (NewBlock) { // Improvement?: Stick the spareblock on the normal "next" list. And just test that it's a spare. 1 less branch!
        if (NewBlock->Owner!=Mem) {
            failed("corrupt13"); // big problem, our cleanspares function assumes this!
        }
		CP("F3");
        Mem->SpareBlock = 0;
        Super_(NewBlock)->BlocksActive++;
		CP("F4");
        return NewBlock;
    }
	CP("F5");
    return 0;
}


static u16 HiddenRef_ (int Size) {
    int N = (1<<kBlockSize) - sizeof(JB_AllocationBlock);
    int N2 = (N * 3) >> 2;
    return N2 / Size;
}


static JB_FreeObject* GetNewBlock (JB_AllocationBlock* CurrBlock) {
    JB_MemoryLayer* Mem = CurrBlock->Owner;
    JB_MemoryWorld* World = &MemoryManager;
    if (!IsDummy(CurrBlock)) {
		CP("A");
        u16 Hidden = Mem->HiddenRefCount;       // trigger re-use of this block before it hits empty.
        if (!Hidden) {
			CP("B");
            Hidden = HiddenRef_(Mem->Class->Size);
            Mem->HiddenRefCount = Hidden;
        }
		CP("C");
        CurrBlock->HiddenObjCount = Hidden;
        CurrBlock->ObjCount -= Hidden;

		CP("D");
        if (JB_AllocationBlock* Spare = ReturnSpare_( Mem ); Spare) {
			CP("E");
            return LinkIn_(Mem, Spare);
		}
    }

	CP("F");
    JB_AllocationBlock* Result = FindAllocBlock_( World );
	CP("G");
    if (!Result) {
		CP("H");
        Result = NewSuperBlock_( Mem, World );
	}
	CP("I");
    return BlockSetup_( Mem, Result, World );
}



static JB_Class* ResetClass_ ( JB_Class* Cls ) {
    auto Mem = &Cls->Memory;
    if (JB_RefCount(Mem) != 2) {
        JB_SetRefCount(Mem, 2);
    }
    Mem->CurrBlock = Cls->DefaultBlock = (JB_AllocationBlock*)&(Cls->Memory.Dummy);
    JB_Class* Result = Cls->NextClass;
    Cls->NextClass = 0;
    Mem->SpareBlock = 0; // why not?
    return Result;
}


static void CleanSpares_ ( JB_SuperBlock* Super ) {
    int N = 1 << kBlockSize;
    JB_AllocationBlock* Curr = StartBlock_(Super);
    JB_AllocationBlock* End = EndBlock_(Super);

    while (Curr < End) {	// not too sure this test is correct!
        JB_MemoryLayer* Mem = Curr->Owner;
        if ( Mem ) {		// Only exists if its a spare, seeing as the superblock's refcount is 0.
            Mem->SpareBlock = 0;
        }
        Curr = JB_Shift(Curr, N);
    }
}



static void PossiblyLast_ (JB_SuperBlock* Super) {
    JB_MemoryWorld* World = &MemoryManager;
    if (World->CurrSuper == Super) {  // issue?
        JB_SuperBlock* Next = Super->Next;
        if (Next == Super) {
            Next = 0;
        }
        World->CurrSuper = Next; // issue?
    }
}


static void JustGetRidOfIt_ (JB_SuperBlock* Super, bool ResettingApp) {
    PossiblyLast_(Super);
    JB_Helper_Unlink( (JB_RingList*)Super );
    if (!ResettingApp) {
        CleanSpares_( Super );
    }
    SuperFree_(Super);
}


static bool IsAlone_ (JB_SuperBlock* Super) {
    return Super->Next == Super;
}


static void SuperBlockFree_ (JB_SuperBlock* Super) {
    JB_MemoryWorld* World = &MemoryManager;
    if ( World->SpareSuper ) {
        JustGetRidOfIt_(Super, false);

    } else if ( !IsAlone_( Super ) ) {
        World->SpareSuper = Super; // issue?
    }
}


static void BlockFree_ ( JB_AllocationBlock* FreeBlock ) {
    Sanity(FreeBlock);
    JB_MemoryLayer* Mem = FreeBlock->Owner;
    JB_SuperBlock* Super = Super_(FreeBlock);
    
    if (Mem->CurrBlock == FreeBlock) {
        JB_AllocationBlock* NewCurr = ReturnSpareHidden_(FreeBlock);
        if (!NewCurr)
            NewCurr = (JB_AllocationBlock*)&(Mem->Dummy);
        SetCurrBlock_(Mem, NewCurr);
    }
    JB_Helper_Unlink((JB_RingList*)FreeBlock);

    if (!Mem->SpareBlock) {
        Mem->SpareBlock = FreeBlock;
		if (JB_RefCount(Mem) == 1)
			FreeBlock->Owner = 0; // oof
		
    } else {
        // return block to superblock

        FreeBlock->PrevBlock = 0;
        FreeBlock->Virtuals = &BlockIsFreeTable;
        FreeBlock->NextBlock = Super->FirstBlock;
        Super->FirstBlock = FreeBlock;
        Sanity(FreeBlock->NextBlock, false); // this might not even be a real block?
		FreeBlock->Owner = 0; // oof
    }

    JB_Decr(Mem); // i hope this works...
    
    int N = --(Super->BlocksActive);
    if (!N) {
        SuperBlockFree_(Super);
    }
}


void JB_DeleteSub_ ( JB_FreeObject* Obj, JB_AllocationBlock* Block ) {
    Obj->Next = Block->FirstFree;
    Block->FirstFree = Obj;
	ObjInBlock(Obj, Block);

    if_usual (--(Block->ObjCount) >= 1) {
        return;
    }

    int Hidden = Block->HiddenObjCount;
    if ( Hidden ) { // unhide
        Block->ObjCount = Hidden;
        Block->HiddenObjCount = 0;
        JB_AllocationBlock* Curr = Block->Owner->CurrBlock;
        if ( IsDummy(Curr) ) {
            SetCurrBlock_(Block->Owner, Block);
        } else {
            JB_Helper_PutBefore( (JB_RingList*)Curr, (JB_RingList*)Block ); // allow it to be allocated from.
        }
        Sanity(Block);
    } else {
        BlockFree_( Block );
    }
}

// This COULD be optimised... so that we can do this with a... "stackless" system!
// it just uses loops. We create a delete-tree using the objects RAM...
// overwriting the memory we have decremented.
// that is... if we are deleting an object-tree... we don't actually need a function stack


// Another opt could be optimised decrementing. 
// Each class gets a 64-bit number, storing all the po itions to destroy objects at.
// could store the delete-info in the behaviour table or the JB_AllocationBlock... either is ok.
//Put off for now.


#if __VM__
	extern CakeVM*			 JB_GlobalVM;
	ivec4* JB_ASM_CallBack	 (CakeVM* V, u32* Code);
#endif


__boiling fpDestructor JB_Destructor (JB_Object* Obj) {
	return GetDestructor_(ObjBlock_(Obj));
}



__boiling void JB_Delete ( JB_FreeObject* Obj ) {
	JB_AllocationBlock* Block = ObjBlock_(Obj);

#if DEBUG
	int N = Block->ObjSize - 12;
#endif

	Sanity(Block);
	fpDestructor Destructor = GetDestructor_(Block);

#if __VM__
	if (((uint64)Destructor) >> 63) {			// VM based destructor
		auto V = JB_GlobalVM;
		auto P = JB_ASM_ProposedStack(V);
		((JB_FreeObject**)(P+2))[0] = Obj;
		JB_ASM_CallBack(V, (u32*)Destructor);
	} else
#endif
	{(Destructor)((JB_Object*)Obj);}
	
	
#if DEBUG
	if (N > 0) {
		byte* Bob = 12 + ((byte*)Obj);
		memset(Bob, 0xfe, N);
	}
#endif
}


void JB_Obj_Destructor (JB_Object* Obj) {
	JB_DeleteSub_((JB_FreeObject*)Obj, ObjBlock_(Obj));
}


static void BlockFindLeakedObject_ (JB_AllocationBlock* Block, JB_Object* Obj, Array* R) {
	if (IsDummy(Block)) { // how???
		debugger;
		return;
	}
	int N = Block->ObjSize; if (N <= 0) return;
	JB_Object* S = (JB_Object*)BlockStart_(Block);
	while (S < (void*)Block) {
		JB_Object** Prop	= JB_Shift((JB_Object**)S, 4); // allow unaligned?
		JB_Object** PropEnd = JB_Shift((JB_Object**)S, N);
		if (JB_RefCount(S) < 1000) {
			while (Prop < PropEnd) {
				if (*Prop == Obj) {
					void JB_Array_Append(Array* R, JB_Object* Obj);
					JB_Array_Append(R, S);
					break;
				}
				Prop = JB_Shift((JB_Object**)Prop, 4);
			}
		}
		S = (JB_Object*)PropEnd;
	}
}


static void SuperFindLeakedObject_ (JB_SuperBlock* Super, JB_Object* Obj,  Array* R) {
	JB_AllocationBlock* Start = StartBlock_(Super);
	JB_AllocationBlock* Finish = EndBlock_(Super);
	do {
		if (Start->Owner)
			BlockFindLeakedObject_(Start, Obj, R);
		Start = JB_Shift(Start, 1 << kBlockSize);
	} while (Start < Finish);
}


void JB_FindLeakedObject (JB_Object* Obj, Array* R) {
    JB_SuperBlock* First = MemoryManager.CurrSuper;
    JB_SuperBlock* Super = First;
    while (Super) {
        SuperFindLeakedObject_(Super, Obj, R);
        Super = Super->Next;
        if (Super == First) break;
    };
}


int64 JB_Class_MemoryUsed (JB_Class* Cls) {
	JB_MemoryWorld* World = &MemoryManager;
	uint C = 0;

    JB_SuperBlock* First = World->CurrSuper;
    JB_SuperBlock* Super = First;
    do {
		JB_AllocationBlock* Start = StartBlock_(Super);
		JB_AllocationBlock* Finish = EndBlock_(Super);

		do {
			auto Owner = Start->Owner;
			C += (Owner and Owner->Class == Cls);
			Start = JB_Shift(Start, 1 << kBlockSize);
		} while (Start < Finish);
		Super = Super->Next;
    } while (Super != First);
    return ((int64)C) << kBlockSize;
}


void JB_Mem__ClassLeakCounter () {
	JB_MemoryWorld* World = &MemoryManager;
	static int Mode;
	if (Mode == 0)
		for (JB_Class* Cls = AllClasses; Cls; Cls = Cls->NextClass)
			Cls->LeakCounter = 0;

    JB_SuperBlock* First = World->CurrSuper;
    JB_SuperBlock* Super = First;
    do {
		JB_AllocationBlock* Start = StartBlock_(Super);
		JB_AllocationBlock* Finish = EndBlock_(Super);

		do {
			auto Owner = Start->Owner;
			int C = Start->ObjCount + Start->HiddenObjCount;
			if (Owner and Owner->Class)
				Owner->Class->LeakCounter += Mode == 1 ? C : -C;
			Start = JB_Shift(Start, 1 << kBlockSize);
		} while (Start < Finish);
		Super = Super->Next;
    } while (Super != First);

	if (Mode == 1) {
		for (JB_Class* Cls = AllClasses; Cls; Cls = Cls->NextClass) {
			int C = Cls->LeakCounter;
			if (C)
				printf("Class: %s gained %i objects\n", Cls->Name, Cls->LeakCounter);
			Cls->LeakCounter = 0;
		}
	} else {
		printf("Classes collected\n");
	}
	Mode = Mode ^ 1;
}


inline JB_Object* Trap_ (JB_FreeObject* Obj) { // trap (  _trap(  trap_( 
//	if (JB_Obj_ID((JB_Object*)Obj)==-1)
//		debugger;
	Obj->FakeRefCount = 0;
    return (JB_Object*)Obj;
}


__hot JB_Object* JB_AllocNew ( JB_AllocationBlock* CurrBlock ) {
	Sanity(CurrBlock);
    auto Obj = CurrBlock->FirstFree;
    if_usual (Obj) {
        CurrBlock->ObjCount++;
        CurrBlock->FirstFree = Obj->Next;
//        Obj->FakeRefCount = 0;
		Sanity(CurrBlock);
        return Trap_(Obj);
    }
	
	return Trap_(GetNewBlock( CurrBlock ));
}


JB_Class* JB_AllClasses () {
	return AllClasses;
}


bool JB_LibInit () {
	auto C = AllClasses;
	if (!C->ClassDepth) {
		while (C) {
			C->ClassDepth = FindClassDepth(C);
			C = C->NextClass;
		}
	}
	return true;
}


bool JB_LibShutdown (bool ShutDown) {
	auto World = &MemoryManager;
	if (!ShutDown)
		return World->Shutdown;
    World->Shutdown = true;
    JB_SuperBlock* First = World->CurrSuper;
    JB_SuperBlock* Super = First;
    JB_Class* Cls = AllClasses; AllClasses = 0;
    while (Cls) {
        Cls = ResetClass_(Cls);
    }

    JB_SuperBlock* Next = 0;
    while (Next != First and World->CurrSuper) {
        Next = Super->Next;
        JustGetRidOfIt_(Super, true);
        Super = Next;
    }
    return true;
}




/////////////////////////////////////////////////////////////////////////////////////////////////////////

JBObject_Behaviour Obj_FuncTable = {(const void*)JB_Obj_Destructor};
JBClassPlace5( JB_Object,		0,			"Object",		Obj_FuncTable );
JBClassPlace( JB_MemoryLayer,	JB_Object,	"MemoryLayer",	JB_Layer_Destructor,	0 );
/////////////////////////////////////////////////////////////////////////////////////////////////////////

}


// tasks and threads... add it when I need it...
// fireballs at da police's heads.


 
 
