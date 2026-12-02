// Desktop sim: on a crash, print what happened and where, instead of exiting silently.
//
// The addresses printed can be turned into file:line with the command it prints:
//   addr2line -f -C -p -e .pio/build/desktop/firmware_desktop.exe ADDRESSES...
#ifdef DESKTOP_SIM

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdio>

static const char *describe_exception(DWORD code) {
	switch (code) {
		case EXCEPTION_ACCESS_VIOLATION:			return "access violation (bad pointer)";
		case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:		return "array bounds exceeded";
		case EXCEPTION_DATATYPE_MISALIGNMENT:		return "misaligned access";
		case EXCEPTION_ILLEGAL_INSTRUCTION:			return "illegal instruction";
		case EXCEPTION_INT_DIVIDE_BY_ZERO:			return "integer divide by zero";
		case EXCEPTION_STACK_OVERFLOW:				return "stack overflow";
		default:									return "exception";
	}
}

// The address the exe was linked to load at.  Windows loads it somewhere else (ASLR) and
// overwrites ImageBase in the in-memory header, so this is read from the file on disk.
static unsigned long long link_base = 0x140000000ULL;	// MinGW's x64 default, if the read fails

static void read_link_base() {
	char path[MAX_PATH];
	if (!GetModuleFileNameA(nullptr, path, sizeof(path)))
		return;
	FILE *exe_file = fopen(path, "rb");
	if (!exe_file)
		return;
	IMAGE_DOS_HEADER dos;
	IMAGE_NT_HEADERS nt;
	if (
		fread(&dos, sizeof(dos), 1, exe_file) == 1
		&& fseek(exe_file, dos.e_lfanew, SEEK_SET) == 0
		&& fread(&nt, sizeof(nt), 1, exe_file) == 1
	) {
		link_base = nt.OptionalHeader.ImageBase;
	}
	fclose(exe_file);
}

// Addresses as addr2line wants them: where they'd be if the exe loaded at link_base.
static unsigned long long to_link_address(void *address) {
	const unsigned char *load_base = (const unsigned char*)GetModuleHandleA(nullptr);
	return (unsigned long long)((const unsigned char*)address - load_base) + link_base;
}

static LONG WINAPI on_crash(EXCEPTION_POINTERS *info) {
	const EXCEPTION_RECORD *record = info->ExceptionRecord;
	fprintf(stderr, "\n[desktop] CRASH: %s (0x%08lx) at 0x%llx\n",
		describe_exception(record->ExceptionCode), record->ExceptionCode,
		to_link_address(record->ExceptionAddress));
	if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2) {
		fprintf(stderr, "[desktop]   tried to %s address 0x%llx\n",
			record->ExceptionInformation[0] == 1 ? "write" : "read",
			(unsigned long long)record->ExceptionInformation[1]);
	}

	// The handler runs on the crashed thread's stack, so this walk includes the frames
	// that led to the crash (after a few of Windows' own).
	void *frames[48];
	const USHORT count = CaptureStackBackTrace(0, 48, frames, nullptr);
	fprintf(stderr, "[desktop] to see where, run:\naddr2line -f -C -p -e .pio/build/desktop/firmware_desktop.exe");
	fprintf(stderr, " 0x%llx", to_link_address(record->ExceptionAddress));
	HMODULE exe = GetModuleHandleA(nullptr);
	for (USHORT i = 0; i < count; i++) {
		HMODULE owner = nullptr;
		GetModuleHandleExA(
			GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			(LPCSTR)frames[i], &owner);
		if (owner == exe)	// skip frames in Windows DLLs
			fprintf(stderr, " 0x%llx", to_link_address(frames[i]));
	}
	fprintf(stderr, "\n");
	fflush(stderr);
	return EXCEPTION_EXECUTE_HANDLER;	// exit
}

void desktop_install_crash_handler() {
	read_link_base();
	SetUnhandledExceptionFilter(on_crash);
}

#endif
