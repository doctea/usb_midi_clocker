// Desktop sim: SD card shim, backed by a folder.
#ifdef DESKTOP_SIM

#include <SD.h>

#include <algorithm>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

SDClass SD;

static std::string sd_root = "sd_card_files";

void desktop_sd_set_root(const char *folder) {
	sd_root = folder;
	std::error_code error;
	fs::create_directories(sd_root, error);
	fprintf(stdout, "[desktop] SD card is the folder %s\n", fs::absolute(sd_root, error).string().c_str());
}

const char *desktop_sd_root() {
	return sd_root.c_str();
}

// "/project1/scene0.txt" or "project1/scene0.txt" -> <root>/project1/scene0.txt
static fs::path host_path(const char *card_path) {
	fs::path result(sd_root);
	if (!card_path)
		return result;
	while (*card_path == '/' || *card_path == '\\')
		card_path++;
	if (*card_path)
		result /= card_path;
	return result;
}

// ---------------------------------------------------------------------------
// File
// ---------------------------------------------------------------------------
bool File::open_path(const char *card_path, int mode) {
	state.reset();
	const fs::path path = host_path(card_path);
	std::error_code error;
	auto opened = std::make_shared<DesktopFileState>();
	opened->host_path = path.string();
	opened->entry_name = path.filename().string();
	if (opened->entry_name.empty())
		opened->entry_name = "/";

	if (fs::is_directory(path, error)) {
		opened->is_directory = true;
		for (const auto &entry : fs::directory_iterator(path, error))
			opened->entries.push_back(entry.path().filename().string());
		std::sort(opened->entries.begin(), opened->entries.end());
		state = opened;
		return true;
	}

	const bool exists = fs::exists(path, error);
	const bool writing = (mode & O_ACCMODE) != O_RDONLY;

	const char *fopen_mode;
	if (!writing) {
		if (!exists)
			return false;
		fopen_mode = "rb";
	} else {
		if (exists && (mode & O_EXCL) && (mode & O_CREAT))
			return false;
		if (!exists && !(mode & O_CREAT))
			return false;
		if (!exists || (mode & O_TRUNC))
			fopen_mode = "w+b";
		else
			fopen_mode = "r+b";
	}

	opened->handle = fopen(opened->host_path.c_str(), fopen_mode);
	if (!opened->handle)
		return false;
	if (writing && (mode & (O_AT_END | O_APPEND)))
		fseek(opened->handle, 0, SEEK_END);
	state = opened;
	return true;
}

int File::available() {
	FILE *file = handle();
	if (!file)
		return 0;
	long current = ftell(file);
	fseek(file, 0, SEEK_END);
	long end = ftell(file);
	fseek(file, current, SEEK_SET);
	return (int)(end - current);
}

int File::read() {
	FILE *file = handle();
	if (!file)
		return -1;
	int c = fgetc(file);
	if (c == EOF)
		return -1;
	return c;
}

int File::peek() {
	FILE *file = handle();
	if (!file)
		return -1;
	int c = fgetc(file);
	if (c == EOF)
		return -1;
	ungetc(c, file);
	return c;
}

int File::read(void *buffer, size_t size) {
	FILE *file = handle();
	if (!file)
		return -1;
	return (int)fread(buffer, 1, size, file);
}

size_t File::write(uint8_t byte) {
	return write(&byte, 1);
}

size_t File::write(const uint8_t *buffer, size_t size) {
	FILE *file = handle();
	if (!file)
		return 0;
	// switching from reading to writing needs a seek in C stdio
	fseek(file, 0, SEEK_CUR);
	return fwrite(buffer, 1, size, file);
}

void File::flush() {
	if (handle())
		fflush(handle());
}

void File::close() {
	if (state && state->handle) {
		fclose(state->handle);
		state->handle = nullptr;
	}
	state.reset();
}

uint64_t File::size() {
	if (!state)
		return 0;
	if (state->handle) {
		fflush(state->handle);
	}
	std::error_code error;
	auto length = fs::file_size(state->host_path, error);
	if (error)
		return 0;
	return length;
}

uint64_t File::position() {
	if (!handle())
		return 0;
	return (uint64_t)ftell(handle());
}

bool File::seek(uint64_t position) {
	if (!handle())
		return false;
	return fseek(handle(), (long)position, SEEK_SET) == 0;
}

bool File::truncate(uint64_t length) {
	if (!state || !state->handle)
		return false;
	fflush(state->handle);
	std::error_code error;
	fs::resize_file(state->host_path, length, error);
	return !error;
}

File File::openNextFile(int mode) {
	File next;
	if (!state || !state->is_directory)
		return next;
	while (state->next_entry < state->entries.size()) {
		const std::string &entry = state->entries[state->next_entry++];
		fs::path child = fs::path(state->host_path) / entry;
		std::error_code error;
		fs::path relative = fs::relative(child, sd_root, error);
		if (error)
			continue;
		std::string card_path = "/" + relative.generic_string();
		if (next.open_path(card_path.c_str(), mode))
			return next;
	}
	return next;
}

bool SdFile::openNext(File *directory, int mode) {
	if (!directory)
		return false;
	File &self = *this;
	self = directory->openNextFile(mode);
	return (bool)self;
}

// ---------------------------------------------------------------------------
// SD
// ---------------------------------------------------------------------------
File SDClass::open(const char *path, int mode) {
	File file;
	file.open_path(path, mode);
	return file;
}

bool SDClass::exists(const char *path) {
	std::error_code error;
	return fs::exists(host_path(path), error);
}

bool SDClass::mkdir(const char *path) {
	std::error_code error;
	fs::create_directories(host_path(path), error);
	return !error;
}

bool SDClass::remove(const char *path) {
	std::error_code error;
	const fs::path target = host_path(path);
	if (fs::is_directory(target, error))
		return false;
	return fs::remove(target, error);
}

bool SDClass::rmdir(const char *path) {
	std::error_code error;
	const fs::path target = host_path(path);
	if (!fs::is_directory(target, error))
		return false;
	return fs::remove(target, error);
}

bool SDClass::rename(const char *from, const char *to) {
	std::error_code error;
	fs::rename(host_path(from), host_path(to), error);
	return !error;
}

#endif
