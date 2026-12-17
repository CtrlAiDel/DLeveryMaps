// A small zip reader for the files Windows' tar.exe refuses: it cannot read Deflate64 (method 9), which
// Windows Explorer uses for big files. Reads stored, Deflate and Deflate64 entries, and checks every CRC.
#include "Core.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <fstream>
#include <memory>
#include <stdexcept>

namespace dlm {

namespace {

using Bytes = const uint8_t*;

[[noreturn]] void Bad(const char* why) { throw std::runtime_error(why); }

uint32_t Crc32(uint32_t crc, Bytes p, size_t n)
{
	static const auto table = [] {
		std::vector<uint32_t> t(256);
		for (uint32_t i = 0; i < 256; ++i) {
			uint32_t c = i;
			for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
			t[i] = c;
		}
		return t;
	}();
	crc = ~crc;
	while (n--) crc = table[(crc ^ *p++) & 255] ^ (crc >> 8);
	return ~crc;
}

// The output file: counts and checks what is written. Nothing above the size promised by the zip.
struct Sink {
	std::ofstream out;
	uint64_t size = 0, limit = 0;
	uint32_t crc = 0;
	void Write(Bytes p, size_t n)
	{
		if (n > limit - size) Bad("the zip is damaged (more data than announced)");
		out.write((const char*)p, (std::streamsize)n);
		if (!out) Bad("cannot write the file (disk full?)");
		crc = Crc32(crc, p, n);
		size += n;
	}
};

struct Huffman {
	uint16_t count[16] = {}, symbol[288] = {};
	void Build(const uint8_t* lengths, int n)
	{
		std::fill(std::begin(count), std::end(count), (uint16_t)0);
		for (int i = 0; i < n; ++i) ++count[lengths[i]];
		count[0] = 0;
		int left = 1;
		uint16_t offs[16] = {};
		for (int l = 1; l < 16; ++l) {
			left = left * 2 - count[l];
			if (left < 0) Bad("the zip is damaged (bad code table)");
			if (l < 15) offs[l + 1] = offs[l] + count[l];
		}
		for (int i = 0; i < n; ++i)
			if (lengths[i]) symbol[offs[lengths[i]]++] = (uint16_t)i;
	}
};

class Inflater {
public:
	Inflater(Bytes p, Bytes end, bool deflate64, Sink& sink) : p_(p), end_(end), d64_(deflate64), sink_(sink), win_(kWindow) {}

	void Run()
	{
		bool last;
		do {
			last = Bits(1) != 0;
			switch (Bits(2)) {
			case 0: Stored(); break;
			case 1: Fixed(); break;
			case 2: Dynamic(); break;
			default: Bad("the zip is damaged (bad block)");
			}
		} while (!last);
		sink_.Write(win_.data(), pos_);
	}

private:
	static constexpr size_t kWindow = 65536; // Deflate64 looks back up to 64 KB

	uint32_t Bits(int n)
	{
		while (have_ < n) {
			if (p_ == end_) Bad("the zip is damaged (it ends too early)");
			bits_ |= (uint64_t)*p_++ << have_;
			have_ += 8;
		}
		uint32_t v = (uint32_t)(bits_ & ((1ull << n) - 1));
		bits_ >>= n;
		have_ -= n;
		return v;
	}
	int Decode(const Huffman& h)
	{
		int code = 0, first = 0, index = 0;
		for (int l = 1; l < 16; ++l) {
			code |= (int)Bits(1);
			const int c = h.count[l];
			if (code - c < first) return h.symbol[index + (code - first)];
			index += c;
			first = (first + c) << 1;
			code <<= 1;
		}
		Bad("the zip is damaged (bad code)");
	}
	void Put(uint8_t b)
	{
		win_[pos_++] = b;
		++total_;
		if (pos_ == kWindow) {
			sink_.Write(win_.data(), kWindow);
			pos_ = 0;
		}
	}
	void Stored()
	{
		Bits(have_ % 8); // to the next whole byte
		const uint32_t n = Bits(16), inv = Bits(16);
		if ((n ^ inv) != 0xFFFF) Bad("the zip is damaged (bad stored block)");
		for (uint32_t i = 0; i < n; ++i) Put((uint8_t)Bits(8));
	}
	void Fixed()
	{
		uint8_t l[288], d[32];
		for (int i = 0; i < 288; ++i) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
		std::fill(std::begin(d), std::end(d), (uint8_t)5);
		lit_.Build(l, 288);
		dist_.Build(d, 32);
		Codes();
	}
	void Dynamic()
	{
		static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
		const int nlit = (int)Bits(5) + 257, ndist = (int)Bits(5) + 1, ncode = (int)Bits(4) + 4;
		if (nlit > 286) Bad("the zip is damaged (bad block header)");
		uint8_t len[288 + 32] = {};
		for (int i = 0; i < ncode; ++i) len[order[i]] = (uint8_t)Bits(3);
		lit_.Build(len, 19);
		std::fill(std::begin(len), std::end(len), (uint8_t)0);
		for (int i = 0; i < nlit + ndist;) {
			int s = Decode(lit_), n = 1;
			uint8_t v = (uint8_t)s;
			if (s == 16) {
				if (!i) Bad("the zip is damaged (bad code lengths)");
				v = len[i - 1];
				n = 3 + (int)Bits(2);
			} else if (s >= 17) {
				v = 0;
				n = s == 17 ? 3 + (int)Bits(3) : 11 + (int)Bits(7);
			}
			if (i + n > nlit + ndist) Bad("the zip is damaged (bad code lengths)");
			while (n--) len[i++] = v;
		}
		lit_.Build(len, nlit);
		dist_.Build(len + nlit, ndist);
		Codes();
	}
	void Codes()
	{
		static const uint16_t lbase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
		static const uint8_t lextra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
		for (;;) {
			int s = Decode(lit_);
			if (s < 256) { Put((uint8_t)s); continue; }
			if (s == 256) return;
			s -= 257;
			if (s >= 29) Bad("the zip is damaged (bad length)");
			// Deflate64: the last length code takes 16 more bits, and there are two more distance codes.
			uint32_t n = d64_ && s == 28 ? 3 + Bits(16) : lbase[s] + Bits(lextra[s]);
			const int d = Decode(dist_);
			if (d >= (d64_ ? 32 : 30)) Bad("the zip is damaged (bad distance)");
			const int extra = d < 2 ? 0 : d / 2 - 1;
			const uint32_t back = d < 2 ? d + 1 : ((2u + (d & 1)) << extra) + 1 + Bits(extra);
			if (back > total_) Bad("the zip is damaged (bad distance)");
			while (n--) Put(win_[(pos_ - back) & (kWindow - 1)]);
		}
	}

	Bytes p_, end_;
	bool d64_;
	Sink& sink_;
	uint64_t bits_ = 0, total_ = 0;
	int have_ = 0;
	std::vector<uint8_t> win_;
	size_t pos_ = 0;
	Huffman lit_, dist_;
};

// The zip, mapped in memory.
struct Mapped {
	HANDLE file = INVALID_HANDLE_VALUE, map = nullptr;
	Bytes data = nullptr;
	uint64_t size = 0;
	explicit Mapped(const fs::path& p)
	{
		file = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
		LARGE_INTEGER n{};
		if (file != INVALID_HANDLE_VALUE && GetFileSizeEx(file, &n) && n.QuadPart > 0) {
			size = (uint64_t)n.QuadPart;
			map = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
			if (map) data = (Bytes)MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0);
		}
	}
	~Mapped()
	{
		if (data) UnmapViewOfFile(data);
		if (map) CloseHandle(map);
		if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
	}
	Mapped(const Mapped&) = delete;
	Mapped& operator=(const Mapped&) = delete;
	Bytes At(uint64_t pos, uint64_t n) const
	{
		if (pos > size || n > size - pos) Bad("the zip is damaged (it ends too early)");
		return data + pos;
	}
	uint64_t Int(uint64_t pos, int n) const
	{
		Bytes p = At(pos, n);
		uint64_t v = 0;
		for (int i = n; i--;) v = v << 8 | p[i];
		return v;
	}
};

// The path of an entry, always inside dest.
fs::path SafePath(const fs::path& dest, const std::string& name, bool utf8)
{
	const UINT cp = utf8 ? CP_UTF8 : CP_OEMCP;
	std::wstring w(MultiByteToWideChar(cp, 0, name.data(), (int)name.size(), nullptr, 0), L'\0');
	MultiByteToWideChar(cp, 0, name.data(), (int)name.size(), w.data(), (int)w.size());
	fs::path out = dest;
	for (size_t i = 0; i <= w.size();) {
		size_t e = std::min(w.find_first_of(L"/\\", i), w.size());
		std::wstring part = w.substr(i, e - i);
		i = e + 1;
		if (part.empty() || part == L".") continue;
		if (part == L".." || part.find(L':') != std::wstring::npos || part.find(L'\0') != std::wstring::npos) Bad("the zip has an unsafe file name");
		out /= part;
	}
	return out;
}

} // namespace

bool ExtractZipBuiltIn(const fs::path& zip, const fs::path& destDir, std::string& err)
{
	std::string name;
	try {
		Mapped z(zip);
		if (!z.data) Bad("cannot read the zip");
		// The directory is at the end of the file, before a comment of up to 64 KB.
		if (z.size < 22) Bad("not a zip file");
		uint64_t end = z.size - 22;
		const uint64_t stop = end > 65535 ? end - 65535 : 0;
		while (z.Int(end, 4) != 0x06054b50) {
			if (end == stop) Bad("not a zip file");
			--end;
		}
		uint64_t count = z.Int(end + 10, 2), pos = z.Int(end + 16, 4);
		if ((count == 0xFFFF || pos == 0xFFFFFFFF) && end >= 20 && z.Int(end - 20, 4) == 0x07064b50) { // zip64
			const uint64_t e64 = z.Int(end - 12, 8);
			if (z.Int(e64, 4) != 0x06064b50) Bad("the zip is damaged (bad directory)");
			count = z.Int(e64 + 32, 8);
			pos = z.Int(e64 + 48, 8);
		}
		for (; count; --count) {
			if (z.Int(pos, 4) != 0x02014b50) Bad("the zip is damaged (bad directory)");
			const uint64_t flags = z.Int(pos + 8, 2), method = z.Int(pos + 10, 2), crc = z.Int(pos + 16, 4);
			uint64_t packed = z.Int(pos + 20, 4), size = z.Int(pos + 24, 4), local = z.Int(pos + 42, 4);
			const uint64_t nameLen = z.Int(pos + 28, 2), extraLen = z.Int(pos + 30, 2), commentLen = z.Int(pos + 32, 2);
			name.assign((const char*)z.At(pos + 46, nameLen), (size_t)nameLen);
			for (uint64_t x = pos + 46 + nameLen, xe = x + extraLen; x + 4 <= xe;) {
				const uint64_t id = z.Int(x, 2), next = x + 4 + z.Int(x + 2, 2);
				x += 4;
				if (id == 1)
					for (uint64_t* v : {&size, &packed, &local})
						if (*v == 0xFFFFFFFF && x + 8 <= next) { *v = z.Int(x, 8); x += 8; }
				x = next;
			}
			pos += 46 + nameLen + extraLen + commentLen;

			const fs::path out = SafePath(destDir, name, (flags & 0x800) != 0);
			if (!name.empty() && (name.back() == '/' || name.back() == '\\')) { fs::create_directories(out); continue; }
			if (flags & 1) Bad("the zip has a password");
			if (z.Int(local, 4) != 0x04034b50) Bad("the zip is damaged (bad entry)");
			const uint64_t start = local + 30 + z.Int(local + 26, 2) + z.Int(local + 28, 2);
			Bytes data = z.At(start, packed);

			fs::create_directories(out.parent_path());
			Sink sink;
			sink.limit = size;
			sink.out.open(out, std::ios::binary | std::ios::trunc);
			if (!sink.out) Bad("cannot create the file");
			if (method == 0) sink.Write(data, (size_t)packed);
			else if (method == 8 || method == 9) std::make_unique<Inflater>(data, data + packed, method == 9, sink)->Run();
			else Bad(("unsupported compression method " + std::to_string(method)).c_str());
			sink.out.close();
			if (!sink.out) Bad("cannot write the file (disk full?)");
			if (sink.size != size || sink.crc != crc) Bad("the zip is damaged (wrong checksum)");
		}
		return true;
	} catch (const std::exception& e) {
		err = (name.empty() ? "" : name + ": ") + e.what();
		return false;
	}
}

} // namespace dlm
