
// Copyright, Theodore H. Smith 2017
// Released under jeebox-licence http://jeebox.org/licence.txt


#include "JB_Umbrella.hpp"



#define __spdsort_type__ JB_Object*
#define __spdsort_func__(fp,b,c,d)  	((ArraySorterComparerInt)fp)(b, c)
#include "spdsort/spdsort.h"

#define kArrayLengthMax (2147483644)

#if __VM__
#undef __SPD_SORT__
#undef __spd_variant__
#undef __spdsort_func__
#define __spd_variant__(fn) (fn##VM) 
#define __spdsort_func__(fp,b,c,d)  ({					\
														\
	auto V = JB_GlobalVM;								\
	auto P = JB_ASM_ProposedStack(V);					\
	((JB_Object**)(P+2))[0] = b;						\
	((JB_Object**)(P+3))[0] = c;						\
	((u32*)JB_ASM_CallBack(V, (u32*)fp))[0];			\
})
// VMSort COULD be optimised but I don't want to ruin my life optimising everything.
// You need to err on one side or the other... and I tend to err on the optimising side
// so... I might as well err the other way, for once.

#include "spdsort/spdsort.h"
#endif


extern "C" {
void JB_Array_Sort (Array* Self, ArraySorterComparerInt fp) {
	int N = JB_Array_Length(Self);
	require0 (N >= 2);
	
	auto Start = Self->_Ptr;
	auto After = Start+N-1; 
	#if __VM__
	if (((IntPtr)fp)>>63)		// speedie func!
		return SpdSortVM((void*)fp, Start, After, nil);
	#endif
	
	SpdSort((void*)fp, Start, After, nil);
}




static bool ReAlloc_ (Array* self, int C) {
	auto X = (JB_Object**)JB_Realloc(self->_Ptr, C*sizeof(JB_Object*));
	if (!X)
		return false;
	self->_Ptr = X;
	self->_Capacity = JB_msize(X)/sizeof(JB_Object*);
	if (self->_Capacity > 100000)
		debugger;
	return true;
}


static bool GrowToLength_ (Array* self, int N, bool Extra) {
	int C = self->_Capacity;
	if (N <= C) {				// fast grow length
		self->_Length = N;
		return true;
	}
	
	if_rare (N > kArrayLengthMax)
        return JB_OutOfUserMemory(N);
	
	if_rare (!ReAlloc_(self, N+((N*Extra)>>1)))
		return false;

	self->_Length = N;
	return true;
}


static void ArrayClear (Array* self) {
	auto P = self->_Ptr;
	self->_Capacity = 0;
	self->_Length = 0;
	self->_Ptr = 0;
	JB_Free(P);
}


static void ShrinkCapacity_ (Array* self, uint Length) {
	if (Length <= 0)
		return ArrayClear(self);
	self->_Length = Length;

	int C = self->_Capacity;
	if (C <= 5  or  Length*2 > C)
		return;
	C = std::max((int)Length, 8);
	ReAlloc_(self, C);
}


int JB_Array_Find (Array* Self, JB_Object* F) {
	if (Self) {
		auto P = Self->_Ptr; 
		int N = Self->_Length;
		int i = 0; 
		while (i < N) {
			if (P[i] == F)
				return i;
			i++;
		}
	}
	return -1;
}


bool JB_Array_AppendCount( Array* self, JB_Object* Value, int Count ) {
	require (Value and Count > 0);
	int n = self->_Length; 
	require(GrowToLength_(self, n+Count, true));
	JB_SetRefCount(Value, JB_RefCount(Value) + Count);
	auto P = self->_Ptr + n;
	auto Pf = P + Count;
	while (P < Pf)
		*P++ = Value;
	return true;
}


bool JB_Array_Append ( Array* self, JB_Object* Value ) {
	if (Value) {
		int n = self->_Length; 
		if (GrowToLength_(self, n+1, true)) {
			JB_Incr(Value);
			self->_Ptr[n] = Value;
			return true;
		}
	}
	return false;
}


bool JB_Array_Insert ( Array* Self, int Pos, JB_Object* Value ) {
	int n = Self->_Length;
	if ( (uint)Pos > n  or  !JB_Array_Append(Self, Value) )
		return false;
	if (Pos == n)
		return true; // already done.
	
	auto P = Self->_Ptr;
	
	auto Curr = P+n;
	auto First = P+Pos;
	while (Curr > First) {
		Curr--;
		Curr[1] = Curr[0];
	}
	First[0] = Value;
	
	return true;
}


static void ArrayDecrDownTo_ (Array* Self, int64 NewLength) {
	int N = Self->_Length - 1;
	auto Curr = Self->_Ptr + N;
	auto First = Self->_Ptr + NewLength;
	while ( Curr >= First ) { // backwards is safer.
		JB_Decr( *Curr-- );
	}
}


void JB_Array_Shrink (Array* Self) {
	int L = Self->_Length;
	if (L < Self->_Capacity)
		ShrinkCapacity_(Self, L);
}

void JB_Array_LengthSet( Array* self, int NewLength ) {
    int Length = self->_Length;	
    if (NewLength >= Length)
		return;
	ArrayDecrDownTo_(self, NewLength);
	ShrinkCapacity_(self, NewLength);
}


bool ObjContainerOK_ (JB_Object* Self, FastString* FS) {
	if (Self->RefCount & 1<<30) {
		JB_FS_AppendCString(FS, "..."); // infinite loop!
		return false;
	}
	Self->RefCount |= 1<<30;
	return true;
}


JB_String* JB_Array_Render (Array* self, FastString* fs_in) {
	FastString* fs = JB_FS__FastNew(fs_in);
	if (!self) {
		JB_FS_AppendCString(fs, "nil");
	} else {
		JB_FS_AppendByte(fs, '[');
		if (ObjContainerOK_(self, fs)) {
			int n = JB_Array_Length(self);
			for_(n) {
				JB_Object* obj = JB_Array_Value(self, i);
				if (i)
					JB_FS_AppendCString(fs, ", ");
				JB_Obj_Render(obj, fs);
			}
			self->RefCount &= ~(1<<30);
		}
		JB_FS_AppendByte(fs, ']');
	}
	return JB_FS_SmartResult(fs, fs_in);
}


void JB_Array_Reverse ( Array* self ) {
    int n = (int)(self->_Length)/2;
    auto F = self->_Ptr;
    for_(n)
        F[i] = F[n-(i+1)];
}


void JB_Array_Remove( Array* self, int Pos ) {
	auto Item = JB_Array_Value(self, Pos);
	if (Item) {
		int N = self->_Length;
		while (Pos < N) {
			self->_Ptr[Pos] = self->_Ptr[Pos+1];
			Pos++;  
		}
		ShrinkCapacity_(self, N-1);
		JB_Decr(Item);
	}
}


void JB_Array_Destructor( Array* self ) {
	if (self->_Ptr) {
		ArrayDecrDownTo_(self, 0);
		ArrayClear(self);
	}
	JB_Obj_Destructor(self);
}


int JB_Array_Length( Array* self ) {
    if (self)
        return (int)(self->_Length);
    return 0;
}


Array* JB_Array_Copy (Array* Self) {
    require(Self);
	Array* Result = JB_Array_Constructor0(nil);
	int n = Self->_Length;
	if (!n)
		return Result;
	if (!GrowToLength_(Result, n, false)) {
		JB_Array_Destructor(Result);
		return 0;
	}

    auto Dest = Result->_Ptr;
    auto After = Dest + n;
    auto Src = Self->_Ptr;
	while (Dest < After) {
		auto O = *Src++;
		*Dest++ = O;
		JB_Incr(O);
	}
    return Result;
}


void JB_Array_Swap (Array* self, uint i, uint j) {
	uint n = JB_Array_Length(self);
	if (i < n and j < n) {
		std::swap(self->_Ptr[i], self->_Ptr[j]);
	}
}


Array* JB_Array_Constructor0 ( Array* self ) {
	JB_New2(Array);
	self->_Length = 0;
	self->_Capacity = 0;
	self->_Ptr = 0;
	self->_Marker = 0;
	return self;
}


int JB_Array_Wipe (Array* self) {
    if (self)
		JB_Array_LengthSet(self, 0);
    return 0;
}


void JB_Array_ValueSet ( Array* Self, int Pos, JB_Object* Value ) {
	if ((u32)Pos < (u32)(Self->_Length)) {
		JB_SetRef(Self->_Ptr[Pos], Value);
	}
}


JB_Object* JB_Array_Pop (Array* Self) {
	if (Self) {
		int n = Self->_Length - 1;
		if (n >= 0) {
			JB_Object* rz = Self->_Ptr[n];
			ShrinkCapacity_(Self, n);
			return rz;
		}
	}
	return nil;
}


JB_Object* JB_Array_Value( Array* self, int Pos ) {
    if (self and (u32)Pos < self->_Length) {
        return self->_Ptr[ Pos ];
    }
    return 0;
}

JB_Object* JB_Array_Last( Array* self, int Pos ) {
    if (self) {
		int N = self->_Length;
		Pos = N - (Pos+1);
		if ((uint)Pos < (uint)N)
			return self->_Ptr[ Pos ];
    }
    return 0;
}


#ifndef AS_LIBRARY
void JB_Array_Shuffle( Array* self ) {
	int n = JB_Array_Length(self);
	require0(n);
	auto Array = self->_Ptr;
	uint64 Hash = JB_Date__Now();
	self->_Marker = 0;

	for_(n) {
		auto ai = Array[i];
		Hash = JB_uint64_hash(JB_uint64_hash(~(uint64)ai xor Hash) + i);
		int i2 = Hash % n;
		Array[i] = Array[i2];
		Array[i2] = ai;
	}
}
#endif


} // 


