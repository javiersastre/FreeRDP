
#include <stdio.h>
#include <winpr/crt.h>
#include <winpr/file.h>
#include <winpr/path.h>
#include <winpr/windows.h>

/* Positions whose low part has its top bit set (2 to 4 GiB) used to be sign extended into a
 * negative offset, so the seek failed. The file is sparse: nothing is written in between. */
static const UINT64 positions[] = { 0x80000010ull, 0xFFFFFFF0ull, 0x100000020ull, 0x180000030ull };

static BOOL get_tmp(char* path, size_t len)
{
	const char template[] = "/tmp/tmpdir.XXXXXX";
	if (len < sizeof(template))
		return FALSE;
	memcpy(path, template, sizeof(template));
	if (!mkdtemp(path))
		return FALSE;
	return winpr_str_append("testfile", path, len, "/");
}

static BOOL check_seek(HANDLE hdl, UINT64 position)
{
	LONG high = (LONG)(position >> 32);
	const DWORD low = SetFilePointer(hdl, (LONG)(UINT32)(position & 0xFFFFFFFF), &high, FILE_BEGIN);
	if ((low != (DWORD)(position & 0xFFFFFFFF)) || (high != (LONG)(position >> 32)))
	{
		(void)fprintf(stderr, "SetFilePointer to %" PRIu64 ": got %" PRIu32 " high %" PRId32 "\n",
		              position, low, high);
		return FALSE;
	}

	const BYTE mark = (BYTE)(position >> 4);
	DWORD done = 0;
	if (!WriteFile(hdl, &mark, 1, &done, nullptr) || (done != 1))
		return FALSE;

	LARGE_INTEGER distance = WINPR_C_ARRAY_INIT;
	LARGE_INTEGER now = WINPR_C_ARRAY_INIT;
	distance.QuadPart = (LONGLONG)position;
	if (!SetFilePointerEx(hdl, distance, &now, FILE_BEGIN) || (now.QuadPart != (LONGLONG)position))
	{
		(void)fprintf(stderr, "SetFilePointerEx to %" PRIu64 " failed\n", position);
		return FALSE;
	}

	BYTE read = 0;
	if (!ReadFile(hdl, &read, 1, &done, nullptr) || (done != 1) || (read != mark))
	{
		(void)fprintf(stderr, "read back at %" PRIu64 " failed\n", position);
		return FALSE;
	}
	return TRUE;
}

int TestFileSetFilePointer(WINPR_ATTR_UNUSED int argc, WINPR_ATTR_UNUSED char* argv[])
{
	int rc = -1;
	char* slash = nullptr;
	char path[MAX_PATH] = WINPR_C_ARRAY_INIT;
	if (!get_tmp(path, sizeof(path)))
		return -1;

	HANDLE hdl = winpr_CreateFile(path, GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_NEW,
	                              FILE_ATTRIBUTE_NORMAL, nullptr);
	if (!hdl || (hdl == INVALID_HANDLE_VALUE))
		goto out;

	for (size_t i = 0; i < ARRAYSIZE(positions); i++)
	{
		if (!check_seek(hdl, positions[i]))
			goto fail;
	}

	/* Without a high part, the low part is signed: a move back from the current position. */
	if (SetFilePointer(hdl, -16, nullptr, FILE_CURRENT) == INVALID_SET_FILE_POINTER)
		goto fail;

	rc = 0;
fail:
	(void)CloseHandle(hdl);
	(void)winpr_DeleteFile(path);
out:
	slash = strrchr(path, (int)'/');
	if (slash)
	{
		*slash = 0;
		(void)winpr_RemoveDirectory(path);
	}
	return rc;
}
