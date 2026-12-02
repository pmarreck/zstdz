/* Public-ABI allocation refusal sweep: no decoder internals or global hooks. */
#include "zstdz_errors.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); exit(1); } } while (0)
#define SLOTS 32

typedef struct {
	void* pointers[SLOTS];
	size_t sizes[SLOTS];
	size_t attempts, successes, frees, live, bytes, fail_at, limit, refusals;
} Ledger;

static Ledger ledger(void) {
	Ledger l={0}; l.fail_at=(size_t)-1; l.limit=(size_t)-1; return l;
}
static void* allocate(void* opaque,size_t size) {
	Ledger* l=(Ledger*)opaque;
	size_t slot;
	void* p;
	++l->attempts;
	if(l->attempts>=l->fail_at || size>l->limit-l->bytes) {
		++l->refusals; return NULL;
	}
	for(slot=0;slot<SLOTS && l->pointers[slot];++slot) {}
	REQUIRE(slot<SLOTS);
	p=malloc(size); REQUIRE(p!=NULL);
	memset(p,0xa5,size); /* Custom storage is not implicitly zero-initialized. */
	l->pointers[slot]=p; l->sizes[slot]=size;
	++l->successes; ++l->live; l->bytes+=size;
	return p;
}
static void deallocate(void* opaque,void* p) {
	Ledger* l=(Ledger*)opaque;
	size_t slot;
	REQUIRE(p!=NULL);
	for(slot=0;slot<SLOTS && l->pointers[slot]!=p;++slot) {}
	REQUIRE(slot<SLOTS); /* Reject double-free and cross-stream ownership. */
	l->pointers[slot]=NULL; --l->live; ++l->frees; l->bytes-=l->sizes[slot];
	free(p);
}
static void empty(const Ledger* l) {
	REQUIRE(l->live==0 && l->bytes==0 && l->successes==l->frees);
}

/* Two valid frames with unknown content size: window grows from 1 KiB to 4 MiB.
 * Hand-specified raw blocks have the independent expected output abcabc. */
static const unsigned char frames[]={
	0x28,0xb5,0x2f,0xfd,0,0,0x19,0,0,'a','b','c',
	0x28,0xb5,0x2f,0xfd,0,0x60,0x19,0,0,'a','b','c'
};
typedef struct {
	size_t result, size;
	unsigned char output[64];
	ZSTDz_ErrorDetail detail;
} Outcome;

static Outcome decode(ZSTDz_DStream* s,const unsigned char* data,size_t size) {
	Outcome o={0};
	size_t offset;
	for(offset=0;offset<size;++offset) {
		ZSTD_inBuffer in={data+offset,1,0};
		while(in.pos<in.size) {
			unsigned char scratch[2];
			ZSTD_outBuffer out={scratch,sizeof(scratch),0};
			size_t before=in.pos;
			o.result=ZSTDz_decompressStream(s,&out,&in);
			if(ZSTD_isError(o.result)) goto done;
			REQUIRE(o.size+out.pos<=sizeof(o.output));
			memcpy(o.output+o.size,scratch,out.pos); o.size+=out.pos;
			REQUIRE(in.pos>before || out.pos>0);
		}
	}
	/* Our tiny raw frames flush before acknowledging their final input byte. */
	o.result=ZSTDz_finishDStream(s);
done:
	o.detail=*ZSTDz_getErrorDetail(s);
	return o;
}
static void valid(const Outcome* o) {
	REQUIRE(o->result==0 && o->size==6 && memcmp(o->output,"abcabc",6)==0);
	REQUIRE(o->detail.kind==ZSTDz_none);
}
static void same(const Outcome* a,const Outcome* b) {
	REQUIRE(a->result==b->result && a->size==b->size);
	REQUIRE(memcmp(a->output,b->output,a->size)==0);
#define FIELD(f) REQUIRE(a->detail.f==b->detail.f)
	FIELD(code); FIELD(kind); FIELD(stage); FIELD(frame_index); FIELD(block_index);
	FIELD(frame_offset); FIELD(input_begin); FIELD(input_end); FIELD(detected_offset);
	FIELD(suspect_begin); FIELD(suspect_end); FIELD(decoded_bytes); FIELD(block_type);
	FIELD(values_present); FIELD(expected); FIELD(actual);
#undef FIELD
}
static void memory_error(ZSTDz_DStream* s,const Outcome* o) {
	ZSTD_inBuffer in={NULL,0,0}; ZSTD_outBuffer out={NULL,0,0};
	REQUIRE(ZSTD_getErrorCode(o->result)==ZSTD_error_memory_allocation);
	REQUIRE(o->detail.code==ZSTD_error_memory_allocation && o->detail.kind==ZSTDz_resource);
	REQUIRE(o->detail.input_begin<=o->detail.input_end && o->detail.input_end<=sizeof(frames));
	REQUIRE(ZSTDz_finishDStream(s)==o->result);
	REQUIRE(ZSTDz_decompressStream(s,&out,&in)==o->result);
}
static void sweep(void) {
	Ledger control=ledger();
	ZSTDz_DStream* s=ZSTDz_createDStreamWithAllocator(allocate,deallocate,&control);
	size_t constructors,total,fail;
	Outcome o;
	REQUIRE(s!=NULL); constructors=control.attempts;
	REQUIRE(constructors>=2 && control.live>=2); /* Wrapper and decoder context. */
	o=decode(s,frames,sizeof(frames)); valid(&o); total=control.attempts;
	REQUIRE(total>constructors); /* Must reach actual decode-time allocations. */
	ZSTDz_freeDStream(s); empty(&control);
	for(fail=1;fail<=total;++fail) {
		Ledger l=ledger(); l.fail_at=fail;
		s=ZSTDz_createDStreamWithAllocator(allocate,deallocate,&l);
		if(fail<=constructors) REQUIRE(s==NULL);
		else {
			REQUIRE(s!=NULL);
			o=decode(s,frames,sizeof(frames)); memory_error(s,&o);
			/* Reuse after refusal must preserve allocator and clear sticky error. */
			l.fail_at=(size_t)-1;
			REQUIRE(ZSTDz_resetDStream(s)==0);
			o=decode(s,frames,sizeof(frames)); valid(&o);
		}
		REQUIRE(l.refusals==1);
		ZSTDz_freeDStream(s); empty(&l);
	}
	printf("Allocation sweep: %zu constructor, %zu decode allocation points; cleanup balanced\n",
		constructors,total-constructors);
}
static void controls(void) {
	size_t n;
	for(n=0;n<sizeof(frames)*2+1;++n) {
		unsigned char data[sizeof(frames)]; size_t size=sizeof(data);
		Ledger l=ledger(); Outcome a,b;
		ZSTDz_DStream* custom=ZSTDz_createDStreamWithAllocator(allocate,deallocate,&l);
		ZSTDz_DStream* normal=ZSTDz_createDStream();
		REQUIRE(custom && normal); memcpy(data,frames,sizeof(data));
		if(n<sizeof(data)) data[n]^=0x80;
		else if(n<sizeof(data)*2) size=n-sizeof(data);
		a=decode(normal,data,size); b=decode(custom,data,size); same(&a,&b);
		if(n==sizeof(data)*2) valid(&a);
		ZSTDz_freeDStream(custom); ZSTDz_freeDStream(normal); empty(&l);
	}
	{
		Ledger l=ledger(); unsigned char bad[sizeof(frames)]; Outcome o;
		ZSTDz_DStream* s=ZSTDz_createDStreamWithAllocator(allocate,deallocate,&l);
		REQUIRE(s); memcpy(bad,frames,sizeof(bad)); bad[6]|=6;
		o=decode(s,bad,sizeof(bad));
		REQUIRE(o.detail.kind==ZSTDz_decoder && o.detail.stage==ZSTDz_block_header);
		REQUIRE(o.detail.input_begin==6 && o.detail.input_end==9);
		ZSTDz_freeDStream(s); empty(&l);
	}
}
static void isolation(void) {
	Ledger a=ledger(),b=ledger(); Outcome o;
	ZSTDz_DStream* first=ZSTDz_createDStreamWithAllocator(allocate,deallocate,&a);
	ZSTDz_DStream* second=ZSTDz_createDStreamWithAllocator(allocate,deallocate,&b);
	ZSTDz_DStream* normal=ZSTDz_createDStream(); size_t before;
	REQUIRE(first && second && normal);
	before=b.attempts; a.fail_at=a.attempts+1;
	o=decode(first,frames,sizeof(frames)); memory_error(first,&o);
	REQUIRE(b.attempts==before && b.refusals==0);
	o=decode(second,frames,sizeof(frames)); valid(&o);
	o=decode(normal,frames,sizeof(frames)); valid(&o);
	ZSTDz_freeDStream(first); empty(&a); REQUIRE(b.live>0);
	REQUIRE(ZSTDz_resetDStream(second)==0);
	o=decode(second,frames,sizeof(frames)); valid(&o);
	ZSTDz_freeDStream(second); empty(&b); ZSTDz_freeDStream(normal);
}
static void dictionary_allocations(void) {
	static const char dictionary[]="raw dictionary bytes for allocation ownership";
	Ledger base=ledger(); size_t start,end,fail,r; Outcome o;
	ZSTDz_DStream* s=ZSTDz_createDStreamWithAllocator(allocate,deallocate,&base);
	REQUIRE(s); start=base.attempts;
	r=ZSTD_DCtx_loadDictionary(ZSTDz_getDCtx(s),dictionary,sizeof(dictionary));
	REQUIRE(!ZSTD_isError(r)); end=base.attempts; REQUIRE(end>start);
	o=decode(s,frames,sizeof(frames)); valid(&o);
	ZSTDz_freeDStream(s); empty(&base);
	for(fail=start+1;fail<=end;++fail) {
		Ledger l=ledger(); l.fail_at=fail;
		s=ZSTDz_createDStreamWithAllocator(allocate,deallocate,&l); REQUIRE(s);
		r=ZSTD_DCtx_loadDictionary(ZSTDz_getDCtx(s),dictionary,sizeof(dictionary));
		REQUIRE(ZSTD_getErrorCode(r)==ZSTD_error_memory_allocation && l.refusals==1);
		/* Borrowed-context configuration returns its own error, not stream detail. */
		ZSTDz_freeDStream(s); empty(&l);
	}
}
static void* plain_allocate(void* opaque,size_t size) {
	REQUIRE(opaque==NULL); return malloc(size);
}
static void plain_free(void* opaque,void* p) {
	REQUIRE(opaque==NULL); free(p);
}
int main(void) {
	Ledger l=ledger();
	REQUIRE(ZSTDz_createDStreamWithAllocator(NULL,deallocate,&l)==NULL);
	REQUIRE(ZSTDz_createDStreamWithAllocator(allocate,NULL,&l)==NULL);
	REQUIRE(ZSTDz_createDStreamWithAllocator(NULL,NULL,&l)==NULL);
	REQUIRE(l.attempts==0 && l.frees==0);
	l.limit=0; REQUIRE(ZSTDz_createDStreamWithAllocator(allocate,deallocate,&l)==NULL);
	empty(&l); ZSTDz_freeDStream(NULL);
	sweep(); controls(); isolation(); dictionary_allocations();
	{
		ZSTDz_DStream* s=ZSTDz_createDStreamWithAllocator(plain_allocate,plain_free,NULL);
		Outcome o; REQUIRE(s); o=decode(s,frames,sizeof(frames)); valid(&o);
		ZSTDz_freeDStream(s);
	}
	puts("Per-stream allocation controls passed"); return 0;
}
