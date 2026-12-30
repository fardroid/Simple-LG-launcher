#include "sys/luna.h"

#include "sys/fs.h"

#include <cstdlib>
#include <unistd.h>
#include <vector>

bool read_as_root (const std::string &path, const std::string &dir, std::string &out, size_t max_bytes) {
	// made here first, so it is the launcher's own and nobody else may read it (a calendar is private); ".new": a leftover is
	// swept with the other unfinished files (storage.cpp)
	std::string made = join_path(dir, "root-XXXXXX.new");
	std::vector<char> name(made.begin(), made.end());
	name.push_back(0);
	int fd = mkstemps(name.data(), 4);
	if (fd < 0) return false;
	close(fd);
	made = name.data();
	bool ok = false;
	std::string said = hbc_exec("cat " + shell_quote(path) + " > " + shell_quote(made) + " && echo copied", 30000, &ok);
	ok = ok && said.find("copied") != std::string::npos && read_file(made, out, max_bytes);
	unlink(made.c_str());
	if (!ok) out.clear();
	return ok;
}
