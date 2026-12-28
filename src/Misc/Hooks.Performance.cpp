#include <Phobos.h>

#include <AbstractClass.h>
#include <ArrayClasses.h>
#include <BasicStructures.h>
#include <GeneralDefinitions.h>
#include <CellClass.h>
#include <MapClass.h>
#include <Surface.h>
#include <Utilities/Macro.h>

#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <emmintrin.h>
#include <intrin.h>

namespace Performance
{
	namespace
	{
		constexpr int DirtyAreaCapacityAddress = 0x00B0CE80;
		constexpr int DirtyAreaCountAddress = 0x00B0CE88;
		constexpr int DirtyAreaVectorAddress = 0x00B0CE7C;

		struct RetailDirtyArea
		{
			RectangleStruct Area;
			unsigned char Refresh;
			unsigned char Padding[3];
		};

		static_assert(sizeof(RetailDirtyArea) == 20);

		inline bool RectValid(const RectangleStruct& rect)
		{
			return rect.Width > 0 && rect.Height > 0;
		}

		inline RectangleStruct RectIntersect(const RectangleStruct& bound, const RectangleStruct& draw)
		{
			if (!RectValid(bound) || !RectValid(draw))
				return {};

			RectangleStruct r = draw;

			if (r.X < bound.X)
			{
				r.Width -= bound.X - r.X;
				r.X = bound.X;
			}

			if (r.Width < 1)
				return {};

			if (r.Y < bound.Y)
			{
				r.Height -= bound.Y - r.Y;
				r.Y = bound.Y;
			}

			if (r.Height < 1)
				return {};

			if (r.X + r.Width > bound.X + bound.Width)
				r.Width -= (r.X + r.Width) - (bound.X + bound.Width);

			if (r.Width < 1)
				return {};

			if (r.Y + r.Height > bound.Y + bound.Height)
				r.Height -= (r.Y + r.Height) - (bound.Y + bound.Height);

			if (r.Height < 1)
				return {};

			return r;
		}

		// Preserves the retail +1 right/bottom expansion when merging dirty bounds.
		inline RectangleStruct RectUnion(const RectangleStruct& rect1, const RectangleStruct& rect2)
		{
			if (RectValid(rect1))
			{
				if (RectValid(rect2))
				{
					RectangleStruct result = rect1;

					if (result.X > rect2.X)
					{
						result.Width += result.X - rect2.X;
						result.X = rect2.X;
					}

					if (result.Y > rect2.Y)
					{
						result.Height += result.Y - rect2.Y;
						result.Y = rect2.Y;
					}

					if (result.X + result.Width < rect2.X + rect2.Width)
						result.Width = (rect2.X + rect2.Width - result.X) + 1;

					if (result.Y + result.Height < rect2.Y + rect2.Height)
						result.Height = (rect2.Y + rect2.Height - result.Y) + 1;

					return result;
				}

				return rect1;
			}

			return rect2;
		}

		bool TryRegisterDirtyArea(RetailDirtyArea* vec, int& count, int cap, RectangleStruct area, bool refresh)
		{
			if (!RectValid(area) || !vec || count < 0)
				return false;

			const int ax1 = area.X + area.Width;
			const int ay1 = area.Y + area.Height;
			int best = INT_MAX;
			int bestIndex = -1;

			for (int i = 0; i < count; ++i)
			{
				const auto& r = vec[i].Area;

				if (!RectValid(r) || r.X >= ax1 || area.X >= r.X + r.Width || r.Y >= ay1 || area.Y >= r.Y + r.Height)
				{
					continue;
				}

				const auto inter = RectIntersect(r, area);

				if (inter.X == area.X && inter.Y == area.Y && inter.Width == area.Width && inter.Height == area.Height)
				{
					if (!refresh || vec[i].Refresh != 0)
						return true;
				}
				else if (inter.X == r.X && inter.Y == r.Y && inter.Width == r.Width && inter.Height == r.Height)
				{
					if (refresh || vec[i].Refresh == 0)
					{
						std::memmove(vec + i, vec + i + 1, static_cast<size_t>(count - i - 1) * sizeof(*vec));
						--count;
						--i;
					}
				}
				else
				{
					const auto whole = RectUnion(r, area);
					const int size = whole.Width * whole.Height;

					if (size < r.Width * r.Height + area.Width * area.Height && size < best)
					{
						best = size;
						bestIndex = i;
					}
				}
			}

			if (bestIndex >= 0)
			{
				auto& entry = vec[bestIndex];
				entry.Area = RectUnion(area, entry.Area);
				entry.Refresh = static_cast<unsigned char>(refresh || entry.Refresh != 0);
				return true;
			}

			if (count >= cap)
				return false;

			vec[count++] = {area, static_cast<unsigned char>(refresh), {}};
			return true;
		}

		inline void FillRow16(unsigned char* dst, int count, WORD value)
		{
			const __m128i pixels = _mm_set1_epi16(static_cast<short>(value));

			while (count >= 8)
			{
				_mm_storeu_si128(reinterpret_cast<__m128i*>(dst), pixels);
				dst += 16;
				count -= 8;
			}

			for (int i = 0; i < count; ++i)
				std::memcpy(dst + 2 * i, &value, sizeof(value));
		}

		bool FastFillRowsSerial(unsigned char* dst, int pitch, int width, int height, int bpp, int color)
		{
			if (!dst || width <= 0 || width > 65536 || height <= 0 || height > 65536 || (bpp != 1 && bpp != 2) || pitch < width * bpp)
			{
				return false;
			}

			const size_t rowBytes = static_cast<size_t>(width * bpp);
			const uint64_t span = static_cast<uint64_t>(height - 1) * pitch + rowBytes;

			if (span > UINTPTR_MAX - reinterpret_cast<uintptr_t>(dst))
				return false;

			for (int y = 0; y < height; ++y)
			{
				auto* row = dst + static_cast<size_t>(y) * pitch;

				if (bpp == 1)
					std::memset(row, color, rowBytes);
				else
					FillRow16(row, width, static_cast<WORD>(color));
			}

			return true;
		}

		void FastFill16(WORD* dst, int count, WORD value)
		{
			if (!dst || count <= 0)
				return;

			FillRow16(reinterpret_cast<unsigned char*>(dst), count, value);
		}

		inline int FastCtz32(unsigned mask)
		{
			unsigned long index;
			_BitScanForward(&index, mask);
			return static_cast<int>(index);
		}

		int FastFindPtr32(const DWORD* vec, int count, DWORD target)
		{
			const __m128i needle = _mm_set1_epi32(static_cast<int>(target));
			int i = 0;

			for (; count - i >= 8; i += 8)
			{
				const __m128i v0 = _mm_cmpeq_epi32(
					_mm_loadu_si128(reinterpret_cast<const __m128i*>(vec + i)), needle);
				const __m128i v1 = _mm_cmpeq_epi32(
					_mm_loadu_si128(reinterpret_cast<const __m128i*>(vec + i + 4)), needle);

				if (_mm_movemask_epi8(_mm_or_si128(v0, v1)) != 0)
				{
					const unsigned m0 = static_cast<unsigned>(_mm_movemask_epi8(v0));

					if (m0)
						return i + (FastCtz32(m0) >> 2);

					return i + 4 + (FastCtz32(static_cast<unsigned>(_mm_movemask_epi8(v1))) >> 2);
				}
			}

			for (; i < count; ++i)
			{
				if (vec[i] == target)
					return i;
			}

			return -1;
		}

		// Reusable hot-path scratch table following the search-table pattern:
		// only bit words that the previous search actually wrote are cleared on
		// Reset, so untouched cache lines stay cold.
		template <class T>
		class SearchTable
		{
			std::uint64_t* Written = nullptr;
			T* Values = nullptr;
			std::size_t ValueCapacity = 0;
			std::size_t WrittenCapacity = 0;
			std::size_t CurrentLength = 0;
			std::size_t DirtyBegin = static_cast<std::size_t>(-1);
			std::size_t DirtyEnd = 0;

		public:
			~SearchTable()
			{
				Release();
			}

			void Release()
			{
				if (Written)
				{
					std::free(Written);
					Written = nullptr;
				}

				if (Values)
				{
					std::free(Values);
					Values = nullptr;
				}

				ValueCapacity = 0;
				WrittenCapacity = 0;
				CurrentLength = 0;
				DirtyBegin = static_cast<std::size_t>(-1);
				DirtyEnd = 0;
			}

			bool Reset(std::size_t length)
			{
				const std::size_t words = (length + 63u) / 64u;

				if (words > WrittenCapacity)
				{
					auto* written = static_cast<std::uint64_t*>(
						std::realloc(Written, words * sizeof(std::uint64_t)));

					if (!written)
						return false;

					Written = written;
					std::memset(Written + WrittenCapacity, 0,
						(words - WrittenCapacity) * sizeof(std::uint64_t));
					WrittenCapacity = words;
				}

				if (length > ValueCapacity)
				{
					auto* values = static_cast<T*>(std::realloc(Values, length * sizeof(T)));

					if (!values)
						return false;

					Values = values;
					ValueCapacity = length;
				}

				const std::size_t clearEnd = DirtyEnd < WrittenCapacity ? DirtyEnd : WrittenCapacity;
				const std::size_t clearBegin = DirtyBegin < clearEnd ? DirtyBegin : clearEnd;

				for (std::size_t i = clearBegin; i < clearEnd; ++i)
					Written[i] = 0;

				DirtyBegin = static_cast<std::size_t>(-1);
				DirtyEnd = 0;
				CurrentLength = length;
				return true;
			}

			bool Contains(std::size_t index) const
			{
				return index < CurrentLength && index < ValueCapacity
					&& ((Written[index >> 6] >> (index & 63u)) & 1u) != 0;
			}

			const T* Find(std::size_t index) const
			{
				return Contains(index) ? &Values[index] : nullptr;
			}

			void Set(std::size_t index, const T& value)
			{
				if (index >= CurrentLength || index >= ValueCapacity)
					return;

				const std::size_t word = index >> 6;

				if (word >= WrittenCapacity)
					return;

				Written[word] |= static_cast<std::uint64_t>(1) << (index & 63u);

				if (word < DirtyBegin)
					DirtyBegin = word;

				if (word + 1 > DirtyEnd)
					DirtyEnd = word + 1;

				Values[index] = value;
			}
		};

		class RadarDirtyDeduper
		{
			// Membership is a packed bit set whose previous search's written
			// words are cleared lazily; switching radars allocates nothing.
			SearchTable<std::uint8_t> Stamped;
			bool Started = false;
			int LastCount = 0;
			uintptr_t LastRadar = 0;

			static int Index(DWORD cell)
			{
				const auto cx = static_cast<short>(cell & 0xFFFFu);
				const auto cy = static_cast<short>(cell >> 16);

				if (static_cast<unsigned>(cx) >= 512u || static_cast<unsigned>(cy) >= 512u)
					return -1;

				return (static_cast<int>(cy) << 9) | static_cast<int>(cx);
			}

		public:
			int TryAdd(uintptr_t radar, DWORD* vec, int& count, int cap, DWORD packedCell)
			{
				const int idx = Index(packedCell);

				if (idx < 0)
					return -1;

				if (!vec || count < 0 || count > cap)
				{
					LastCount = INT_MAX;
					return -1;
				}

				if (!Started || radar != LastRadar || count == 0 || count < LastCount)
				{
					if (!Stamped.Reset(512u * 512u))
						return -1;

					Started = true;
					LastRadar = radar;
					LastCount = 0;
				}

				for (; LastCount < count; ++LastCount)
				{
					const int prior = Index(vec[LastCount]);

					if (prior >= 0)
						Stamped.Set(static_cast<std::size_t>(prior), 1);
				}

				if (Stamped.Contains(static_cast<std::size_t>(idx)))
					return 1;

				if (count == cap)
				{
					LastCount = INT_MAX;
					return -1;
				}

				vec[count++] = packedCell;
				Stamped.Set(static_cast<std::size_t>(idx), 1);
				LastCount = count;
				return 2;
			}
		};

		RadarDirtyDeduper RadarDedup;

		inline WORD* WrapBuffer16(WORD* ptr, uintptr_t end, size_t byteSize)
		{
			if (reinterpret_cast<uintptr_t>(ptr) >= end)
				ptr = reinterpret_cast<WORD*>(reinterpret_cast<uintptr_t>(ptr) - byteSize);

			return ptr;
		}

		bool BrightnessTableMatchesFormula(const unsigned char* table)
		{
			if (!table)
				return true;

			static const unsigned char* CachedTable = nullptr;
			static bool CachedResult = false;

			if (CachedTable == table)
				return CachedResult;

			bool matches = true;

			for (unsigned p = 0; p < 256 && matches; ++p)
			{
				for (unsigned a = 0; a < 256; ++a)
				{
					const unsigned expected = p * a / 127;
					const unsigned char value = table[(p << 8) + a];

					if (value != static_cast<unsigned char>(expected > 255 ? 255 : expected))
					{
						matches = false;
						break;
					}
				}
			}

			CachedTable = table;
			CachedResult = matches;
			return matches;
		}

		void FastAlphaShapeDraw16(WORD* alphaPtr, const unsigned char* shapePtr,
								  int width, int height, int shapeSkip, int alphaSkip,
								  uintptr_t alphaEnd, size_t alphaSize, const unsigned char* brightnessTable)
		{
			if (!alphaPtr || !shapePtr || width <= 0 || height <= 0 || !alphaEnd || !alphaSize)
				return;

			auto drawPixel = [](WORD& a, unsigned char p, const unsigned char* table)
			{
				if (p == 127 && a <= 255)
					return;

				if (table && a <= 255)
					a = table[(static_cast<unsigned>(p) << 8) + a];
				else
				{
					const int value = static_cast<int>(p) * static_cast<int>(a) / 127;
					a = static_cast<WORD>(value > 255 ? 255 : value);
				}
			};

			const uintptr_t start = reinterpret_cast<uintptr_t>(alphaPtr);
			const uint64_t pitch = static_cast<uint64_t>(width) + alphaSkip;
			const bool canUseSimd = BrightnessTableMatchesFormula(brightnessTable);

			if (canUseSimd && alphaSkip >= 0 && start < alphaEnd && (static_cast<uint64_t>(height) * pitch + 2u) * 2u < alphaEnd - start)
			{
				const __m128i zero = _mm_setzero_si128();
				const __m128i neutral = _mm_set1_epi8(127);
				const __m128i reciprocal = _mm_set1_epi16(static_cast<short>(0x8103));
				const __m128i limit = _mm_set1_epi16(255);

				for (int y = 0; y < height; ++y)
				{
					int x = 0;

					for (; width - x >= 8; x += 8)
					{
						const __m128i s8 = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(shapePtr + x));
						const __m128i eq = _mm_cmpeq_epi8(s8, neutral);

						if ((_mm_movemask_epi8(eq) & 0xFF) == 0xFF)
							continue;

						auto* out = reinterpret_cast<__m128i*>(alphaPtr + x);
						const __m128i a16 = _mm_loadu_si128(out);

						if (_mm_movemask_epi8(_mm_cmpeq_epi16(_mm_srli_epi16(a16, 8), zero)) == 0xFFFF)
						{
							const __m128i p16 = _mm_unpacklo_epi8(s8, zero);
							const __m128i prod = _mm_mullo_epi16(p16, a16);
							const __m128i q = _mm_srli_epi16(_mm_mulhi_epu16(prod, reciprocal), 6);
							_mm_storeu_si128(out, _mm_min_epi16(q, limit));
						}
						else
						{
							for (int i = x; i < x + 8; ++i)
								drawPixel(alphaPtr[i], shapePtr[i], brightnessTable);
						}
					}

					for (; x < width; ++x)
						drawPixel(alphaPtr[x], shapePtr[x], brightnessTable);

					if (y + 1 < height)
					{
						shapePtr += width + shapeSkip;
						alphaPtr += width + alphaSkip;
					}
				}

				return;
			}

			alphaPtr = WrapBuffer16(alphaPtr, alphaEnd, alphaSize);

			for (int y = 0; y < height; ++y)
			{
				for (int x = 0; x < width; ++x)
				{
					drawPixel(*alphaPtr, *shapePtr++, brightnessTable);
					alphaPtr = WrapBuffer16(alphaPtr + 1, alphaEnd, alphaSize);
				}

				alphaPtr = WrapBuffer16(alphaPtr + alphaSkip, alphaEnd, alphaSize);

				if (y + 1 < height)
					shapePtr += shapeSkip;
			}
		}

		inline DWORD ReadField32(const unsigned char* base, unsigned offset)
		{
			DWORD value;
			std::memcpy(&value, base + offset, sizeof(value));
			return value;
		}

		bool BuildingTracksAnim(DWORD building, DWORD target)
		{
			const auto* bldg = reinterpret_cast<const unsigned char*>(building);
			const __m128i needle = _mm_set1_epi32(static_cast<int>(target));

			auto match4 = [&](unsigned offset)
			{
				return _mm_cmpeq_epi32(
					_mm_loadu_si128(reinterpret_cast<const __m128i*>(bldg + offset)), needle);
			};

			const int tracked = static_cast<int>(ReadField32(bldg, 0x548));
			const int last = static_cast<int>(ReadField32(bldg, 0x5AC));
			const __m128i singles = _mm_cmpeq_epi32(_mm_setr_epi32(tracked, last, tracked, last), needle);
			const __m128i anims0 = _mm_or_si128(match4(0x55C), match4(0x56C));
			const __m128i anims1 = _mm_or_si128(match4(0x57C), match4(0x58C));
			const __m128i anims2 = _mm_or_si128(match4(0x59C), singles);
			const __m128i fires = _mm_or_si128(match4(0x5C8), match4(0x5D8));
			const __m128i matches = _mm_or_si128(_mm_or_si128(anims0, anims1), _mm_or_si128(anims2, fires));

			if (_mm_movemask_epi8(matches) != 0)
				return true;

			return ReadField32(bldg, 0x12C) == target || ReadField32(bldg, 0x130) == target || ReadField32(bldg, 0x1D4) == target || ReadField32(bldg, 0x2C8) == target || ReadField32(bldg, 0x54C) == target;
		}
	}

	using Address = DWORD;
	using QueryInt = int(__thiscall*)(Address);
	using QueryType = Address(__thiscall*)(Address);

	struct CellWord
	{
		short x;
		short y;
	};

	static_assert(sizeof(CellWord) == 4);

	template <class T>
	inline T Read(Address address, unsigned offset = 0)
	{
		T result;
		std::memcpy(&result, reinterpret_cast<const void*>(address + offset), sizeof(T));
		return result;
	}

	template <class T>
	inline void Write(Address address, const T& value, unsigned offset = 0)
	{
		std::memcpy(reinterpret_cast<void*>(address + offset), &value, sizeof(T));
	}

	template <class Function>
	inline Function Method(Address object, unsigned slot)
	{
		return Read<Function>(Read<Address>(object), slot);
	}

	inline int AbsValue(int value)
	{
		return value < 0 ? -value : value;
	}

	inline std::int64_t AbsValue64(std::int64_t value)
	{
		return value < 0 ? -value : value;
	}

#pragma region Rendering

	struct CpuSurfaceView
	{
		unsigned char* base = nullptr;
		int width = 0, height = 0, pitch = 0, bpp = 0;
	};

	bool LockedDSurface16(Address surface, CpuSurfaceView& view)
	{
		if (!surface || Read<Address>(surface) != 0x7E85D4 || Read<int>(surface, 0x0C) <= 0
			|| Read<int>(surface, 0x10) != 2)
		{
			return false;
		}

		const Address desc = Read<Address>(surface, 0x20);
		view.base = Read<unsigned char*>(surface, 0x14);
		view.width = Read<int>(surface, 4);
		view.height = Read<int>(surface, 8);
		view.pitch = desc ? Read<int>(desc, 0x10) : 0;
		view.bpp = 2;
		return view.base && view.width > 0 && view.height > 0 && view.pitch / 2 >= view.width
			&& std::uint64_t(view.pitch) * view.height <= UINTPTR_MAX - reinterpret_cast<Address>(view.base);
	}

	// Return a CPU-accessible view for BSurface (0x7E2070) or a locked DSurface (0x7E85D4).
	bool GetCpuSurfaceView(Address surface, CpuSurfaceView& view)
	{
		if (!surface)
			return false;

		const Address vt = Read<Address>(surface);

		if (vt == 0x7E2070)
		{
			const int width = Read<int>(surface, 4);
			const int height = Read<int>(surface, 8);
			const int bpp = Read<int>(surface, 0x10);
			unsigned char* pBase = Read<unsigned char*>(surface, 0x14);

			if (width <= 0 || height <= 0 || (bpp != 1 && bpp != 2) || !pBase)
				return false;

			const int size = Read<int>(surface, 0x18);

			if (size > 0 && static_cast<std::int64_t>(width) * height * bpp > size)
				return false;

			view.base = pBase;
			view.width = width;
			view.height = height;
			view.bpp = bpp;
			view.pitch = width * bpp;
			return true;
		}

		if (vt == 0x7E85D4)
			return LockedDSurface16(surface, view);

		return false;
	}

	// Fast serial fill for BSurface (0x7E2070) and validated locked 16bpp DSurface
	// (0x7E85D4); unsupported surface layouts fall back to the original routine.
	DEFINE_HOOK(0x7BB161, XSurface_FillRect_Fast, 0x7)
	{
		GET(Surface*, pSurface, EDI);
		GET(void*, pBuffer, ESI);

		if (!pSurface || !pBuffer || !R->EBP())
			return 0;

		const DWORD vtable = *Make_Pointer<DWORD>(reinterpret_cast<uintptr_t>(pSurface));

		if (vtable != 0x7E2070 && vtable != 0x7E85D4)
			return 0;

		std::uintptr_t surfaceBase = 0;
		std::uint64_t surfaceBytes = 0;

		if (vtable == 0x7E85D4)
		{
			const std::uintptr_t surfaceAddr = reinterpret_cast<std::uintptr_t>(pSurface);

			if (*Make_Pointer<unsigned char>(surfaceAddr + 0x18)
				|| *Make_Pointer<int>(surfaceAddr + 0x0C) <= 0
				|| *Make_Pointer<int>(surfaceAddr + 0x10) != 2)
			{
				return 0;
			}

			const int surfaceWidth = *Make_Pointer<int>(surfaceAddr + 4);
			const int surfaceHeight = *Make_Pointer<int>(surfaceAddr + 8);
			const std::uintptr_t base = *Make_Pointer<std::uintptr_t>(surfaceAddr + 0x14);
			const std::uintptr_t desc = *Make_Pointer<std::uintptr_t>(surfaceAddr + 0x20);
			const int surfacePitch = desc ? *Make_Pointer<int>(desc + 0x10) : 0;

			if (surfaceWidth <= 0 || surfaceHeight <= 0 || !base || surfacePitch / 2 < surfaceWidth)
				return 0;

			const std::uint64_t total = static_cast<std::uint64_t>(surfacePitch) * surfaceHeight;
			if (surfacePitch <= 0 || total > UINTPTR_MAX - base)
				return 0;

			surfaceBase = base;
			surfaceBytes = total;
		}
		else
		{
			CpuSurfaceView view;

			if (!GetCpuSurfaceView(reinterpret_cast<Address>(pSurface), view))
				return 0;

			surfaceBase = reinterpret_cast<std::uintptr_t>(view.base);
			surfaceBytes = static_cast<std::uint64_t>(view.pitch) * view.height;
		}

		const int bpp = pSurface->GetBytesPerPixel();
		const int width = R->Base<int>(-0x24);
		const int height = R->Base<int>(-0x20);
		const int pitch = R->Base<int>(0x0C);
		const int color = R->Base<int>(0x10);

		if (width <= 0 || height <= 0 || pitch <= 0 || (bpp != 1 && bpp != 2)
			|| static_cast<std::int64_t>(pitch) < static_cast<std::int64_t>(width) * bpp)
			return 0;

		const std::uintptr_t bufferAddr = reinterpret_cast<std::uintptr_t>(pBuffer);

		if (bufferAddr < surfaceBase)
			return 0;

		const std::uint64_t offset = bufferAddr - surfaceBase;
		const std::uint64_t span = static_cast<std::uint64_t>(height - 1) * pitch
			+ static_cast<std::uint64_t>(width) * bpp;

		if (offset > surfaceBytes || span > surfaceBytes - offset)
			return 0;

		if (FastFillRowsSerial(reinterpret_cast<unsigned char*>(pBuffer), pitch, width, height, bpp, color))
			return 0x7BB31C;

		return 0;
	}

	// SSE2 16-bit clear for the depth buffer.
	DEFINE_HOOK(0x7BCAF0, ZBuffer_Set_FastClear, 0x5)
	{
		WORD* dst = R->Stack<WORD*>(0x4);
		const int size = R->Stack<int>(0x8);
		const WORD value = R->Stack<WORD>(0xC);

		if (size <= 0 || !dst)
			return 0x7BCB43;

		if (size < 16)
			return 0;

		FastFill16(dst, size, value);
		return 0x7BCB43;
	}

	// SSE2 16-bit clear for the alpha buffer.
	DEFINE_HOOK(0x410E70, ABuffer_Set_FastClear, 0x5)
	{
		WORD* dst = R->Stack<WORD*>(0x4);
		const int size = R->Stack<int>(0x8);
		const WORD value = R->Stack<WORD>(0xC);

		if (size <= 0 || !dst)
			return 0x410EC3;

		if (size < 16)
			return 0;

		FastFill16(dst, size, value);
		return 0x410EC3;
	}

	struct BoxRect
	{
		int x = 0;
		int y = 0;
		int width = 0;
		int height = 0;

		bool Valid() const
		{
			return width > 0 && height > 0;
		}
	};

	inline BoxRect IntersectRect(const BoxRect& bound, const BoxRect& draw)
	{
		if (!bound.Valid() || !draw.Valid())
			return {};

		BoxRect r = draw;

		if (r.x < bound.x)
		{
			r.width -= bound.x - r.x;
			r.x = bound.x;
		}

		if (r.width < 1)
			return {};

		if (r.y < bound.y)
		{
			r.height -= bound.y - r.y;
			r.y = bound.y;
		}

		if (r.height < 1)
			return {};

		if (r.x + r.width > bound.x + bound.width)
			r.width -= (r.x + r.width) - (bound.x + bound.width);

		if (r.width < 1)
			return {};

		if (r.y + r.height > bound.y + bound.height)
			r.height -= (r.y + r.height) - (bound.y + bound.height);

		if (r.height < 1)
			return {};

		return r;
	}

	struct ChannelShifts
	{
		int r_right, r_left, g_right, g_left, b_right, b_left;
	};

	struct RingBuf16
	{
		std::uintptr_t start, end;
		std::size_t size;
		int width, offset, bounds_y, scroll;

		bool Valid() const
		{
			return start && start < end && end - start == size && width > 0
				&& size >= static_cast<std::size_t>(width) * 2u;
		}

		std::uintptr_t WrapOverflow(std::uintptr_t p) const
		{
			if (p >= end)
				p -= size;

			return p;
		}

		std::uintptr_t WrapUnderflow(std::uintptr_t p) const
		{
			if (p < start)
				p += size;

			return p;
		}

		std::uint16_t* OffsetAt(int x, int y) const
		{
			const auto py = static_cast<std::int64_t>(y) - bounds_y;

			if (!Valid() || py < 0 || x < 0 || x >= width)
				return nullptr;

			const auto bytes = (static_cast<std::uint64_t>(py) * width + x) * 2u;

			if (bytes >= size)
				return nullptr;

			const auto addr = WrapOverflow(start + static_cast<std::uintptr_t>(bytes) + offset);

			if (addr < start || addr >= end)
				return nullptr;

			return reinterpret_cast<std::uint16_t*>(addr);
		}
	};

	inline int ComputeCode(double x, double y, const BoxRect& r)
	{
		int code = 0;

		if (x < r.x)
			code |= 1;

		if (x >= double(r.x) + r.width)
			code |= 2;

		if (y < r.y)
			code |= 4;

		if (y >= double(r.y) + r.height)
			code |= 8;

		return code;
	}

	inline bool ClipLineToRect(int& x0_out, int& y0_out, int& x1_out, int& y1_out, const BoxRect& rect)
	{
		if (!rect.Valid())
			return false;

		double x0 = x0_out, y0 = y0_out, x1 = x1_out, y1 = y1_out;
		int code0 = ComputeCode(x0, y0, rect), code1 = ComputeCode(x1, y1, rect);

		if ((code0 | code1) == 0)
			return true;

		if ((code0 & code1) != 0)
			return false;

		const double slope_y = y1 != y0 ? (x1 - x0) / (y1 - y0) : 0.0;
		const double slope_x = x1 != x0 ? (y1 - y0) / (x1 - x0) : 0.0;

		for (int i = 0; i < 16; ++i)
		{
			const int code = code0 ? code0 : code1;
			double x, y;

			if (code & 4)
			{
				y = rect.y;
				x = x0 + (y - y0) * slope_y;
			}
			else if (code & 8)
			{
				y = double(rect.y) + rect.height - 1;
				x = x0 + (y - y0) * slope_y;
			}
			else if (code & 2)
			{
				x = double(rect.x) + rect.width - 1;
				y = y0 + (x - x0) * slope_x;
			}
			else
			{
				x = rect.x;
				y = y0 + (x - x0) * slope_x;
			}

			if (code0)
			{
				x0 = x;
				y0 = y;
				code0 = ComputeCode(x, y, rect);
			}
			else
			{
				x1 = x;
				y1 = y;
				code1 = ComputeCode(x, y, rect);
			}

			if ((code0 | code1) == 0)
			{
				x0_out = static_cast<int>(x0);
				y0_out = static_cast<int>(y0);
				x1_out = static_cast<int>(x1);
				y1_out = static_cast<int>(y1);
				return true;
			}

			if ((code0 & code1) != 0)
				return false;
		}

		return false;
	}

	inline bool ClipRGBLineWithDepth(int& sx, int& sy, int& ex, int& ey, int& start_depth, int& end_depth,
									 const BoxRect& clipped)
	{
		sx += clipped.x;
		sy += clipped.y;
		ex += clipped.x;
		ey += clipped.y;

		auto swapInt = [](int& a, int& b)
		{
			const int tmp = a;
			a = b;
			b = tmp;
		};

		if (sx > ex)
		{
			swapInt(sx, ex);
			swapInt(sy, ey);
			swapInt(start_depth, end_depth);
		}

		const int px = sx, py = sy, ux = ex, uy = ey, z1 = start_depth, z2 = end_depth;

		if (!ClipLineToRect(sx, sy, ex, ey, clipped))
			return false;

		if (sx == px && sy == py && ex == ux && ey == uy)
			return true;

		// Both depths use truncated distances measured from the opposite original endpoint.
		auto distance = [](int x0, int y0, int x1, int y1)
		{
			const double dx = double(x0) - x1, dy = double(y0) - y1;
			return static_cast<int>(sqrt(dy * dy + dx * dx));
		};

		const int full = distance(px, py, ux, uy);

		if (full > 0)
		{
			auto amount = [&](int length)
			{
				return AbsValue(static_cast<int>(double(length) / double(full) * double(z1 - z2)));
			};

			if (ex != ux || ey != uy)
			{
				const int amt = amount(distance(px, py, ex, ey));
				end_depth = z1 < z2 ? z1 + amt : z1 - amt;
			}

			if (sx != px || sy != py)
			{
				const int amt = amount(distance(sx, sy, ux, uy));
				start_depth = z2 > z1 ? z2 - amt : z2 + amt;
			}
		}

		return true;
	}

	inline std::uint16_t BrightenPixel16(std::uint16_t pixel, int red_add, int green_add, int blue_add,
										 const ChannelShifts& sh)
	{
		int red = ((pixel >> sh.r_right) << sh.r_left) & 0xFF;
		int green = ((pixel >> sh.g_right) << sh.g_left) & 0xFF;
		int blue = ((pixel >> sh.b_right) << sh.b_left) & 0xFF;
		red += red_add;
		green += green_add;
		blue += blue_add;

		int excess = 0, full = 0;

		if (red >= 255)
		{
			full = 1;
			excess = red - 255;
		}

		if (green >= 255)
		{
			++full;
			excess += green - 255;
		}

		if (blue >= 255)
		{
			++full;
			excess += blue - 255;
		}

		if (full != 0 && full < 3)
		{
			if (full == 1)
				excess >>= 1;

			if (red < 255)
				red += excess;

			if (green < 255)
				green += excess;

			if (blue < 255)
				blue += excess;
		}

		if (blue > 255)
			blue = 255;

		if (green > 255)
			green = 255;

		if (red > 255)
			red = 255;

		return static_cast<std::uint16_t>(((red >> sh.r_left) << sh.r_right)
			| ((green >> sh.g_left) << sh.g_right) | ((blue >> sh.b_left) << sh.b_right));
	}

	// Fast 16bpp RGB multiplying-line rasterizer with depth/alpha rings and clipping.
	bool FastDrawRGBMultiplyingLine16(unsigned char* base, int width, int height, int pitch,
									  const BoxRect& cliprect, int sx, int sy, int ex, int ey,
									  const unsigned char* color, float intensity, int zstart, int zend,
									  const RingBuf16& zring, const RingBuf16& aring,
									  const ChannelShifts& sh, bool& drew)
	{
		drew = false;

		if (!base || !color || width <= 0 || height <= 0 || pitch / 2 < width
			|| (reinterpret_cast<std::uintptr_t>(base) & 1u) || (pitch & 1)
			|| std::uint64_t(pitch) * height > UINTPTR_MAX - reinterpret_cast<std::uintptr_t>(base)
			|| !_finite(intensity) || intensity < 0.0f || intensity > (INT32_MAX / UINT16_MAX) / 255.0f)
		{
			return false;
		}

		auto validShifts = [](int right, int left)
		{
			return right >= 0 && right <= 15 && left >= 0 && left <= 8;
		};

		if (!validShifts(sh.r_right, sh.r_left) || !validShifts(sh.g_right, sh.g_left)
			|| !validShifts(sh.b_right, sh.b_left))
		{
			return false;
		}

		auto validRing = [](const RingBuf16& ring)
		{
			const auto rowBytes = std::size_t(ring.width) * 2u;
			return ring.Valid() && !(ring.start & 1u) && !(ring.end & 1u) && !(ring.offset & 1)
				&& ring.start >= rowBytes && UINTPTR_MAX - ring.end >= rowBytes;
		};

		if (!validRing(zring) || !validRing(aring) || aring.width != zring.width)
			return false;

		const int r = static_cast<int>(color[0] * intensity);
		const int g = static_cast<int>(color[1] * intensity);
		const int b = static_cast<int>(color[2] * intensity);

		if (r < 8 && g < 8 && b < 8)
			return true;

		if (!cliprect.Valid())
			return true;

		if (cliprect.x == INT32_MIN || cliprect.y == INT32_MIN
			|| std::int64_t(cliprect.x) + cliprect.width > INT32_MAX
			|| std::int64_t(cliprect.y) + cliprect.height > INT32_MAX)
		{
			return false;
		}

		const BoxRect clipped = IntersectRect({ 0, 0, width, height }, cliprect);

		if (!clipped.Valid())
			return true;

		auto safeCoord = [](int v)
		{
			return v >= -INT32_MAX / 4 && v <= INT32_MAX / 4;
		};

		if (!safeCoord(sx) || !safeCoord(sy) || !safeCoord(ex) || !safeCoord(ey)
			|| clipped.x > INT32_MAX / 2 || clipped.y > INT32_MAX / 2
			|| AbsValue64(static_cast<std::int64_t>(zend) - zstart) > INT32_MAX / 2)
		{
			return false;
		}

		if (!ClipRGBLineWithDepth(sx, sy, ex, ey, zstart, zend, clipped))
			return true;

		auto* zb = zring.OffsetAt(sx, sy);
		auto* ab = aring.OffsetAt(sx, sy);

		if (!zb || !ab)
			return false;

		auto* buffer = base + std::size_t(sy) * pitch + std::size_t(sx) * 2u;
		const int dx = ex - sx, dy = ey - sy, dz = zend - zstart;
		int row_pitch = pitch, zwidth = zring.width, zwrap = -1;

		if (dy < 0)
		{
			row_pitch = -row_pitch;
			zwidth = -zwidth;
			zwrap = 1;
		}

		const int zstep = dz < 0 ? -1 : 1, abs_dy = AbsValue(dy), abs_dz = AbsValue(dz);
		const int dx2 = 2 * dx, dy2 = 2 * abs_dy, dz2 = 2 * abs_dz;
		auto z = static_cast<std::uint16_t>(std::int64_t(zstart)
			+ static_cast<short>(std::int64_t(zring.bounds_y) + zring.scroll) - sy - clipped.y);

		auto wrap_y = [zwidth](std::uint16_t*& p, const RingBuf16& ring)
		{
			const auto next = reinterpret_cast<std::uintptr_t>(p) + static_cast<std::uintptr_t>(zwidth) * 2u;
			p = reinterpret_cast<std::uint16_t*>(zwidth > 0 ? ring.WrapOverflow(next) : ring.WrapUnderflow(next));
		};

		auto step_x = [&]()
		{
			zb = reinterpret_cast<std::uint16_t*>(zring.WrapOverflow(reinterpret_cast<std::uintptr_t>(zb) + 2u));
		};

		auto plot = [&](std::uint16_t* dst)
		{
			const int alpha = *ab;

			if (z < *zb && alpha != 0)
				*dst = BrightenPixel16(*dst, (alpha * r) >> 7, (alpha * g) >> 7, (alpha * b) >> 7, sh);
		};

		if (abs_dz > dx && abs_dz > abs_dy)
		{
			int xdelta = dy2 - abs_dz;
			int ydelta = dx2 - abs_dz;
			int offset = 0;

			for (int i = abs_dz; i != 0; --i)
			{
				plot(reinterpret_cast<std::uint16_t*>(buffer + offset));

				if (xdelta > 0)
				{
					buffer += row_pitch;
					xdelta -= dz2;
					wrap_y(zb, zring);
					wrap_y(ab, aring);
					z = static_cast<std::uint16_t>(z + zwrap);
				}

				if (ydelta > 0)
				{
					step_x();
					offset += 2;
					ydelta -= dz2;
				}

				z = static_cast<std::uint16_t>(z + zstep);
				ydelta += dx2;
				xdelta += dy2;
			}
		}
		else if (dx > abs_dy)
		{
			int ydelta = dy2 - dx;
			int zdelta = dz2 - dx;

			for (int i = 0; i < dx; ++i)
			{
				plot(reinterpret_cast<std::uint16_t*>(buffer) + i);

				if (ydelta > 0)
				{
					buffer += row_pitch;
					ydelta -= dx2;
					wrap_y(zb, zring);
					wrap_y(ab, aring);
					z = static_cast<std::uint16_t>(z + zwrap);
				}

				if (zdelta > 0)
				{
					z = static_cast<std::uint16_t>(z + zstep);
					zdelta -= dx2;
				}

				step_x();
				ydelta += dy2;
				zdelta += dz2;
			}
		}
		else
		{
			int xdelta = dx2 - abs_dy;
			int zdelta = dz2 - abs_dy;
			int offset = 0;

			for (int i = abs_dy; i != 0; --i)
			{
				plot(reinterpret_cast<std::uint16_t*>(buffer + offset));

				if (xdelta > 0)
				{
					step_x();
					offset += 2;
					xdelta -= dy2;
				}

				if (zdelta > 0)
				{
					z = static_cast<std::uint16_t>(z + zstep);
					zdelta -= dy2;
				}

				xdelta += dx2;
				zdelta += dz2;
				buffer += row_pitch;
				wrap_y(zb, zring);
				wrap_y(ab, aring);
				z = static_cast<std::uint16_t>(z + zwrap);
			}
		}

		drew = true;
		return true;
	}

	// Fast serial RGB multiplying-line rasterizer for locked DSurface16; any
	// unsupported surface/depth/alpha state falls back to the original line routine.
	DEFINE_HOOK(0x4BDF00, Surface_DrawRGBMultiplyingLine_Fast, 7)
	{
		if (!R->ESP())
			return 0;

		CpuSurfaceView view;

		if (!LockedDSurface16(R->ECX(), view))
			return 0;

		const BoxRect* cliprect = Read<const BoxRect*>(R->ESP(), 0x04);
		const int* startpoint = Read<const int*>(R->ESP(), 0x08);
		const int* endpoint = Read<const int*>(R->ESP(), 0x0C);
		const unsigned char* color = Read<const unsigned char*>(R->ESP(), 0x10);

		if (!cliprect || !startpoint || !endpoint || !color)
			return 0;

		const Address depth = Read<Address>(0x00887644);
		const Address alpha = Read<Address>(0x0087E8A4);

		if (!depth || !alpha)
			return 0;

		const auto readRing = [](Address buffer) -> RingBuf16
		{
			return {
				Read<Address>(buffer, 0x18), Read<Address>(buffer, 0x1C), Read<std::size_t>(buffer, 0x20),
				Read<int>(buffer, 0x28), Read<int>(buffer, 0x10), Read<int>(buffer, 0x04), Read<int>(buffer, 0x24)
			};
		};

		const ChannelShifts sh{
			Read<int>(0x008A0DD0), Read<int>(0x008A0DD4),
			Read<int>(0x008A0DE0), Read<int>(0x008A0DE4),
			Read<int>(0x008A0DD8), Read<int>(0x008A0DDC)
		};

		bool drew = false;

		if (!FastDrawRGBMultiplyingLine16(view.base, view.width, view.height, view.pitch, *cliprect,
			startpoint[0], startpoint[1], endpoint[0], endpoint[1], color, Read<float>(R->ESP(), 0x14),
			Read<int>(R->ESP(), 0x18), Read<int>(R->ESP(), 0x1C),
			readRing(depth), readRing(alpha), sh, drew))
		{
			return 0;
		}

		R->EAX(drew ? 1u : 0u);
		return 0x004BE9B3u;
	}

	bool BlitClip(BoxRect& drect, const BoxRect& dwindow, BoxRect& srect, const BoxRect& swindow)
	{
		if (drect.width == srect.width && drect.height == srect.height)
		{
			if (drect.x < 0)
			{
				srect.x += -drect.x;
				srect.width -= -drect.x;
				drect.width -= -drect.x;
				drect.x = 0;
			}

			if (drect.y < 0)
			{
				srect.y += -drect.y;
				srect.height -= -drect.y;
				drect.height -= -drect.y;
				drect.y = 0;
			}

			int rightspill = (drect.x + drect.width) - dwindow.width;

			if (rightspill > 0)
			{
				srect.width -= rightspill;
				drect.width -= rightspill;
			}

			int bottomspill = (drect.y + drect.height) - dwindow.height;

			if (bottomspill > 0)
			{
				srect.height -= bottomspill;
				drect.height -= bottomspill;
			}

			if (srect.x < 0)
			{
				drect.x += -srect.x;
				srect.width -= -srect.x;
				drect.width -= -srect.x;
				srect.x = 0;
			}

			if (srect.y < 0)
			{
				drect.y += -srect.y;
				srect.height -= -srect.y;
				drect.height -= -srect.y;
				srect.y = 0;
			}

			rightspill = (srect.x + srect.width) - swindow.width;

			if (rightspill > 0)
			{
				srect.width -= rightspill;
				drect.width -= rightspill;
			}

			bottomspill = (srect.y + srect.height) - swindow.height;

			if (bottomspill > 0)
			{
				srect.height -= bottomspill;
				drect.height -= bottomspill;
			}
		}
		else
		{
			drect = IntersectRect(drect, dwindow);
			srect = IntersectRect(srect, swindow);
		}

		return drect.Valid() && srect.Valid();
	}

	// Serial fast surface copy for BSurface or locked DSurface pairs; unsupported
	// layouts, clips, or size mismatches fall back to the original blit.
	DEFINE_HOOK(0x7BBDB4, Surface_XSurfaceBlit_Fast, 0x7)
	{
		if (!R->ESP())
			return 0;

		const Address dstSurf = R->ESI();
		const Address srcSurf = Read<Address>(R->ESP(), 0x30);

		if (!dstSurf || !srcSurf || dstSurf == srcSurf)
			return 0;

		CpuSurfaceView dstView{}, srcView{};

		if (!GetCpuSurfaceView(dstSurf, dstView) || !GetCpuSurfaceView(srcSurf, srcView))
			return 0;

		if (dstView.bpp != srcView.bpp || (dstView.bpp != 1 && dstView.bpp != 2))
			return 0;

		BoxRect srect = Read<BoxRect>(R->ESP(), 0x04);
		BoxRect drect = Read<BoxRect>(R->ESP(), 0x14);

		if (drect.width != srect.width || drect.height != srect.height || drect.width <= 0 || drect.height < 32)
			return 0;

		if (!BlitClip(drect, { 0, 0, dstView.width, dstView.height }, srect, { 0, 0, srcView.width, srcView.height }))
			return 0;

		if (drect.width != srect.width || drect.height != srect.height)
			return 0;

		const std::size_t rowBytes = static_cast<std::size_t>(drect.width) * dstView.bpp;

		for (int y = 0; y < drect.height; ++y)
		{
			std::memcpy(dstView.base + static_cast<std::size_t>(drect.y + y) * dstView.pitch
				+ static_cast<std::size_t>(drect.x) * dstView.bpp,
				srcView.base + static_cast<std::size_t>(srect.y + y) * srcView.pitch
				+ static_cast<std::size_t>(srect.x) * srcView.bpp,
				rowBytes);
		}

		R->EAX(1);
		return 0x007BBE06u;
	}

	// Merge/deduplicate dirty rectangles while preserving the retail +1 expansion.
	DEFINE_HOOK(0x6D2790, TacticalClass_RegisterDirtyArea_Fast, 0x9)
	{
		const auto area = R->Stack<RectangleStruct>(0x4);
		const bool refresh = R->Stack<unsigned char>(0x14) != 0;
		auto* vec = *Make_Pointer<RetailDirtyArea*>(DirtyAreaVectorAddress);
		const int cap = *Make_Pointer<int>(DirtyAreaCapacityAddress);
		int count = *Make_Pointer<int>(DirtyAreaCountAddress);

		if (!vec && count > 0)
			return 0;

		const bool handled = TryRegisterDirtyArea(vec, count, cap, area, refresh);
		*Make_Pointer<int>(DirtyAreaCountAddress) = count;

		return handled ? 0x6D2B3F : 0;
	}

	// Deduplicate radar background cell updates using per-radar generation stamps.
	DEFINE_HOOK(0x6551C0, RadarClass_BackgroundDirty_Fast, 0x6)
	{
		const DWORD pThis = R->ECX();
		const auto pCell = R->Stack<CellStruct*>(0x4);

		if (!pThis || !pCell)
			return 0;

		const DWORD packedCell = *reinterpret_cast<DWORD*>(pCell);
		auto* vec = *Make_Pointer<DWORD*>(pThis + 0x1228);
		const int cap = *Make_Pointer<int>(pThis + 0x122C);
		int count = *Make_Pointer<int>(pThis + 0x1234);
		const int result = RadarDedup.TryAdd(pThis, vec, count, cap, packedCell);

		if (result == 1)
			return 0x655248;

		if (result != 2)
			return 0;

		*Make_Pointer<int>(pThis + 0x1234) = count;
		*Make_Pointer<unsigned char>(pThis + 0x14D9) = 1;
		return 0x655248;
	}

	struct SightRingEntry
	{
		short dx, dy, occX, occY;
		std::uint8_t reqSight;
	};

	const SightRingEntry* SightRingTable(int& outMaxOcc)
	{
		static SightRingEntry* Table = nullptr;
		static int MaxOcc = 0;
		static bool Initialized = false;

		if (Initialized)
		{
			outMaxOcc = MaxOcc;
			return Table;
		}

		if (Read<std::uint32_t>(0x00ABD494) == 0)
			return nullptr;

		if (!Table)
		{
			Table = static_cast<SightRingEntry*>(std::calloc(369u, sizeof(SightRingEntry)));

			if (!Table)
				return nullptr;
		}

		int occBound = 0;

		for (int i = 0; i < 369; ++i)
		{
			const CellWord c = Read<CellWord>(0x00ABD490, static_cast<unsigned>(i * 4));
			CellWord occ{ 0, 0 };

			if (i < 309)
			{
				occ = Read<CellWord>(0x00ABCF60, static_cast<unsigned>(i * 4));
				const int ox = occ.x < 0 ? -static_cast<int>(occ.x) : static_cast<int>(occ.x);
				const int oy = occ.y < 0 ? -static_cast<int>(occ.y) : static_cast<int>(occ.y);

				if (ox > occBound)
					occBound = ox;

				if (oy > occBound)
					occBound = oy;
			}

			const int adx = c.x < 0 ? -static_cast<int>(c.x) : static_cast<int>(c.x);
			const int dist = static_cast<int>(sqrt(double(c.x) * c.x + double(c.y) * c.y));
			Table[i] = { c.x, c.y, occ.x, occ.y,
				static_cast<std::uint8_t>(adx > dist ? adx : dist) };
		}

		MaxOcc = occBound;
		Initialized = true;
		outMaxOcc = MaxOcc;
		return Table;
	}

	bool InRadarCell(int x, int y, int playW, int playH)
	{
		return (x + y > playW) && (x - y < playW) && (y - x < playW) && (x + y <= playW + 2 * playH);
	}

	bool SightBoxReady(int cx, int cy, int reach, const Address* arrayPtr)
	{
		const int left = cx - reach, right = cx + reach, top = cy - reach, bottom = cy + reach;

		if (left < 0 || right >= 512 || top < 0 || bottom >= 512)
			return false;

		for (int y = top; y <= bottom; ++y)
		{
			const Address* row = arrayPtr + (y << 9);

			for (int x = left; x <= right; ++x)
			{
				if (!row[x])
					return false;
			}
		}

		return true;
	}

	Address LookupCellSerial(const Address* arrayPtr, int x, int y)
	{
		const int idx = (y << 9) + x;

		if (idx >= 0 && idx < 0x40000)
		{
			const Address c = arrayPtr[idx];

			if (c)
				return c;
		}

		const CellWord raw{ static_cast<short>(x), static_cast<short>(y) };
		Write(0x00ABDC74, raw);
		return 0x00ABDC50;
	}

	// Serial sight-ring reveal using the cached ring table and cell lookup cache.
	DEFINE_HOOK(0x567602, TacticalClass_RevealArea1_Fast, 0x5)
	{
		if (R->EBP() != 0x0087F7E8)
			return 0;

		const int count = static_cast<int>(R->ESI());

		if (count <= 0)
			return 0x005678B7;

		const int sightRange = Read<int>(R->ESP(), 0x5C);

		if (sightRange <= 0 || sightRange > 10 || count > 309)
			return 0;

		const Address spreadPtr = Read<Address>(R->ESP(), 0x10);

		if (spreadPtr < 0x00ABD490 || ((spreadPtr - 0x00ABD490) & 3u) != 0)
			return 0;

		const int startIdx = static_cast<int>((spreadPtr - 0x00ABD490) >> 2);

		if (startIdx < 0 || startIdx + count > 309)
			return 0;

		int maxOcc = 0;
		const SightRingEntry* ring = SightRingTable(maxOcc);

		if (!ring)
			return 0;

		const Address* arrayPtr = Read<const Address*>(R->EBP(), 0x13C);
		const int arrayLen = Read<int>(R->EBP(), 0x140);
		const Address rule = Read<Address>(0x008871E0);

		if (!arrayPtr || arrayLen < 0x40000 || !rule)
			return 0;

		const int cellX = Read<short>(R->ESP(), 0x28);
		const int cellY = Read<short>(R->ESP(), 0x2A);
		const int hoffX = Read<short>(R->ESP(), 0x40);
		const int hoffY = Read<short>(R->ESP(), 0x42);
		const int cellHeight = Read<int>(R->ESP(), 0x24);
		const int playW = Read<int>(R->EBP(), 0xF4);
		const int playH = Read<int>(R->EBP(), 0xF8);
		const Address house = Read<Address>(R->ESP(), 0x60);
		const bool edge = Read<unsigned char>(R->ESP(), 0x64) != 0;
		const bool dontMap = Read<unsigned char>(R->ESP(), 0x68) != 0;
		const bool unfog = Read<unsigned char>(R->ESP(), 0x6C) != 0;
		const bool byHeight = Read<unsigned char>(R->ESP(), 0x70) != 0;
		const bool increase = Read<unsigned char>(R->ESP(), 0x74) != 0;
		const bool checkHeight = byHeight && (Read<unsigned char>(rule, 0x17EE) != 0);

		using FogCellFn = void(__thiscall*)(Address, const CellWord*, Address);
		using RevealFogFn = bool(__thiscall*)(Address, const CellWord*, Address, int);
		using UnshroudFn = void(__thiscall*)(Address);

		for (int i = 0; i < count; ++i)
		{
			const auto& ent = ring[startIdx + i];
			const int nx = cellX + ent.dx;
			const int ny = cellY + ent.dy;

			if (ent.reqSight > sightRange || !InRadarCell(nx, ny, playW, playH))
				continue;

			const Address cellptr = LookupCellSerial(arrayPtr, nx, ny);

			if (checkHeight)
			{
				const int ox = nx - hoffX + ent.occX;
				const int oy = ny - hoffY + ent.occY;
				const Address occPtr = LookupCellSerial(arrayPtr, ox, oy);

				if (static_cast<signed char>(Read<signed char>(occPtr, 0x11B)) > cellHeight + 3)
					continue;
			}

			std::uint32_t f140 = Read<std::uint32_t>(cellptr, 0x140);
			f140 &= ~0x40u;
			Write(cellptr, f140, 0x140);

			const std::uint32_t f12c = Read<std::uint32_t>(cellptr, 0x12C);

			if (unfog)
			{
				if (!(f12c & 0x08u) || (f140 & 0x03u) == 0x03u)
					continue;
			}
			else if (dontMap || (((f12c & 0x18u) == 0x18u) && ((f140 & 0x03u) == 0x03u)))
			{
				continue;
			}

			if (edge)
			{
				const int cx = Read<short>(cellptr, 0x24);
				const int cy = Read<short>(cellptr, 0x26);

				if ((cx == 7 && cy == playW + 5) || (cx == 13 && cy == playW + 11)
					|| (cx == playH + 13 && cy == playW + playH - 15))
				{
					continue;
				}
			}

			const CellWord newCell{ static_cast<short>(nx), static_cast<short>(ny) };

			if (unfog)
				reinterpret_cast<FogCellFn>(0x004A9DD0)(0x0087F7E8, &newCell, house);
			else if (increase)
				reinterpret_cast<RevealFogFn>(0x00653830)(0x0087F7E8, &newCell, house, 0);
			else
				reinterpret_cast<UnshroudFn>(0x004876F0)(cellptr);
		}

		return 0x005678B7;
	}

	// Serial shadow/dirty-cell reveal with sight box bounds validation.
	DEFINE_HOOK(0x567E9A, TacticalClass_RevealArea3_Fast, 0x6)
	{
		const Address mapSelf = Read<Address>(R->ESP(), 0x10);

		if (mapSelf != 0x0087F7E8)
			return 0;

		const int count = Read<int>(R->ESP(), 0x20);

		if (count <= 0)
			return 0x00567F5C;

		if (count > 369)
			return 0;

		const Address tactical = Read<Address>(0x00887324);
		const Address spreadPtr = R->EBP();

		if (!tactical || spreadPtr < 0x00ABD490 || ((spreadPtr - 0x00ABD490) & 3u) != 0)
			return 0;

		const int startIdx = static_cast<int>((spreadPtr - 0x00ABD490) >> 2);

		if (startIdx < 0 || startIdx + count > 369)
			return 0;

		const Address* arrayPtr = Read<const Address*>(mapSelf, 0x13C);
		const int arrayLen = Read<int>(mapSelf, 0x140);
		const int centerX = static_cast<short>(R->ESI());
		const int centerY = static_cast<short>(R->EDI());

		if (!arrayPtr || arrayLen < 0x40000 || !SightBoxReady(centerX, centerY, 12, arrayPtr))
			return 0;

		using CellShadowFn = char(__thiscall*)(Address, const CellWord*, int);
		using FlagCellFn = void(__thiscall*)(Address, Address);

		for (int i = 0; i < count; ++i)
		{
			const auto off = Read<CellWord>(spreadPtr, static_cast<unsigned>(i * 4));
			const CellWord cell{ static_cast<short>(centerX + off.x), static_cast<short>(centerY + off.y) };
			const Address cptr = arrayPtr[(static_cast<int>(cell.y) << 9) + static_cast<int>(cell.x)];
			const char occ = reinterpret_cast<CellShadowFn>(0x006D8700)(tactical, &cell, 0);

			if (occ != Read<char>(cptr, 0x120))
			{
				Write(cptr, occ, 0x120);
				Write<unsigned char>(cptr, 1, 0x138);
				reinterpret_cast<FlagCellFn>(0x006DA7D0)(Read<Address>(0x00887324), cptr);
			}
		}

		return 0x00567F5C;
	}

	// Reusable scratch buffer for inline layer Y-key sorting.
	class LayerSortScratch
	{
		int* Keys = nullptr;
		int Capacity = 0;

	public:
		~LayerSortScratch()
		{
			if (Keys)
				std::free(Keys);
		}

		int* Ensure(int count)
		{
			if (count <= Capacity)
				return Keys;

			int* keys = static_cast<int*>(std::realloc(Keys, static_cast<size_t>(count) * sizeof(int)));

			if (!keys)
				return nullptr;

			Keys = keys;
			Capacity = count;
			return Keys;
		}
	};

	static LayerSortScratch LayerSortKeys;

	bool TryInlineSortY(Address obj, int& outKey)
	{
		if (!obj)
			return false;

		const Address vt = Read<Address>(obj);

		if (vt < 0x7E1608 || vt > 0x811074 - 0xC0)
			return false;

		const Address sortFn = Read<Address>(vt, 0xB8);
		const Address renderFn = Read<Address>(vt, 0xAC);
		const Address centerFn = Read<Address>(vt, 0x48);

		if (sortFn == 0x5F6BD0 && renderFn == 0x41BE00 && centerFn == 0x5F65A0)
		{
			outKey = static_cast<int>(static_cast<std::uint32_t>(Read<int>(obj, 0xA0))
				+ static_cast<std::uint32_t>(Read<int>(obj, 0x9C)));
			return true;
		}

		if (sortFn == 0x449410 && renderFn == 0x459EF0)
		{
			const Address btype = Read<Address>(obj, 0x520);

			if (!btype)
				return false;

			const std::uint32_t base = (static_cast<std::uint32_t>(Read<int>(obj, 0xA0)) - 0x80u)
				+ (static_cast<std::uint32_t>(Read<int>(obj, 0x9C)) - 0x80u);
			const int adj = (Read<unsigned char>(btype, 0x16C5) ? 32 : 0)
				- (Read<unsigned char>(btype, 0x16B7) ? 16 : 0);
			outKey = static_cast<int>(base + static_cast<std::uint32_t>(adj));
			return true;
		}

		if (sortFn == 0x422BC0 && renderFn == 0x41BE00 && centerFn == 0x422BE0)
		{
			const Address owner = Read<Address>(obj, 0xCC);
			std::uint32_t ox = 0, oy = 0;

			if (owner)
			{
				const Address ovt = Read<Address>(owner);

				if (ovt < 0x7E1608 || ovt > 0x811074 - 0xC0 || Read<Address>(ovt, 0x48) != 0x5F65A0)
					return false;

				ox = static_cast<std::uint32_t>(Read<int>(owner, 0x9C));
				oy = static_cast<std::uint32_t>(Read<int>(owner, 0xA0));
			}

			const std::uint32_t cx = ox + static_cast<std::uint32_t>(Read<int>(obj, 0x9C));
			const std::uint32_t cy = oy + static_cast<std::uint32_t>(Read<int>(obj, 0xA0));
			outKey = static_cast<int>(cy + cx + static_cast<std::uint32_t>(Read<int>(obj, 0x104)));
			return true;
		}

		return false;
	}

	void SinglePassBubble(Address* items, const int* keys, int count)
	{
		if (count < 2)
			return;

		Address curObj = items[0];
		int curKey = keys[0];

		for (int i = 0; i < count - 1; ++i)
		{
			const Address nextObj = items[i + 1];
			const int nextKey = keys[i + 1];

			if (nextKey < curKey)
			{
				items[i] = nextObj;
				items[i + 1] = curObj;
			}
			else
			{
				curObj = nextObj;
				curKey = nextKey;
			}
		}
	}

	// Inline Y-key sort for known object layer sort functions; unknown sort
	// callbacks fall back to the original sort path.
	DEFINE_HOOK(0x551A41, TacticalClass_LayerSort_Fast, 0x7)
	{
		if (R->EBX() != 0 || !R->EBP())
			return 0;

		const int count = Read<int>(R->EBP(), 0x10);
		const Address vecAddress = Read<Address>(R->EBP(), 0x04);

		if (count < 2 || !vecAddress)
			return 0;

		static bool Busy = false;

		if (Busy)
			return 0;

		Busy = true;

		struct BusyReset
		{
			bool& Flag;
			~BusyReset() { Flag = false; }
		} reset{ Busy };

		Address* items = reinterpret_cast<Address*>(vecAddress);
		int* keys = LayerSortKeys.Ensure(count);

		if (!keys)
			return 0;

		for (int i = 0; i < count; ++i)
		{
			if (!TryInlineSortY(items[i], keys[i]))
				return 0;
		}

		SinglePassBubble(items, keys, count);
		return 0x00551A7F;
	}

	// Inline TacticalClass::GetOcclusion (0x6D8700). Units and hover jumpjets query
	// this for a neighborhood every frame; the retail path makes nine out-of-line
	// cell lookups and reshapes the neighbor coordinates on the stack each time.
	// The lookup order, InvalidCell stamping and sign-extended result are preserved.
	struct ShadowNeighbor
	{
		short X;
		short Y;
		int Bit;
	};

	constexpr ShadowNeighbor ShadowNeighbors[8] = {
		{ -1, -1, 0x40 }, { 0, -1, 0x80 }, { 1, -1, 0x01 },
		{ -1, 0, 0x20 }, { 1, 0, 0x02 },
		{ -1, 1, 0x10 }, { 0, 1, 0x08 }, { 1, 1, 0x04 },
	};

	const signed char* const ShadowFrames = reinterpret_cast<const signed char*>(0x7F4194u);
	constexpr unsigned AltFlagsOffset = offsetof(CellClass, AltFlags);
	constexpr unsigned FlagsOffset = offsetof(CellClass, Flags);
	constexpr std::uint32_t AltCovered = static_cast<std::uint32_t>(AltCellFlags::Clear);
	constexpr std::uint32_t AltSeen = static_cast<std::uint32_t>(AltCellFlags::Mapped);
	constexpr std::uint32_t FogCovered = static_cast<std::uint32_t>(CellFlags::Revealed);
	constexpr std::uint32_t FogSeen = static_cast<std::uint32_t>(CellFlags::EdgeRevealed);

	static inline int ShadowOf(const volatile CellStruct& cell, unsigned flagsOffset,
		std::uint32_t covered, std::uint32_t seen)
	{
		auto const& map = MapClass::Instance;
		const Address center = reinterpret_cast<Address>(
			map.GetCellAt(CellStruct { cell.X, cell.Y }));
		const std::uint32_t centerFlags = Read<std::uint32_t>(center, flagsOffset);

		if (!(centerFlags & seen))
			return (centerFlags & covered) ? -1 : -2;

		int index = 0;

		for (auto const& neighbor : ShadowNeighbors)
		{
			const CellStruct at {
				static_cast<short>(cell.X + neighbor.X),
				static_cast<short>(cell.Y + neighbor.Y)
			};
			const Address nearby = reinterpret_cast<Address>(map.GetCellAt(at));

			if (!(Read<std::uint32_t>(nearby, flagsOffset) & seen))
				index |= neighbor.Bit;
		}

		return ShadowFrames[index];
	}

	// The retail callers pass a flag slot for both fixed-mode entries, so keep the
	// same __thiscall layout while computing only the mode each call site wants.
	class TacticalClassPerf final
	{
	public:
		int GetShroudFrame(const volatile CellStruct& cell, bool) const
		{
			return ShadowOf(cell, AltFlagsOffset,
				AltCovered, AltSeen);
		}

		int GetFogFrame(const volatile CellStruct& cell, bool) const
		{
			return ShadowOf(cell, FlagsOffset,
				FogCovered, FogSeen);
		}

		int GetOcclusion(const volatile CellStruct& cell, bool useShroudFrame) const
		{
			return ShadowOf(cell,
				useShroudFrame ? FlagsOffset : AltFlagsOffset,
				useShroudFrame ? FogCovered : AltCovered,
				useShroudFrame ? FogSeen : AltSeen);
		}
	};

	DEFINE_FUNCTION_JUMP(LJMP, 0x6D8700, TacticalClassPerf::GetOcclusion);

	// Fixed-mode shroud callers.
	DEFINE_FUNCTION_JUMP(CALL, 0x480202, TacticalClassPerf::GetShroudFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x4A98FD, TacticalClassPerf::GetShroudFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x4A99F5, TacticalClassPerf::GetShroudFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x4A9A8B, TacticalClassPerf::GetShroudFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x4A9D09, TacticalClassPerf::GetShroudFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x4AA08E, TacticalClassPerf::GetShroudFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x4AA14A, TacticalClassPerf::GetShroudFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x4AA1E1, TacticalClassPerf::GetShroudFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x567F27, TacticalClassPerf::GetShroudFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x578232, TacticalClassPerf::GetShroudFrame);

	// Fixed-mode fog callers.
	DEFINE_FUNCTION_JUMP(CALL, 0x48023E, TacticalClassPerf::GetFogFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x4A9935, TacticalClassPerf::GetFogFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x4A9B32, TacticalClassPerf::GetFogFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x4A9BC8, TacticalClassPerf::GetFogFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x4A9D41, TacticalClassPerf::GetFogFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x4A9E16, TacticalClassPerf::GetFogFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x4A9EDA, TacticalClassPerf::GetFogFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x4A9F75, TacticalClassPerf::GetFogFrame);
	DEFINE_FUNCTION_JUMP(CALL, 0x4ACD0B, TacticalClassPerf::GetFogFrame);

	// SIMD alpha-shape compositing; falls back to the brightness table when it is
	// not equivalent to the linear formula.
	DEFINE_HOOK(0x421579, AlphaShapeClass_Draw_All_Fast, 0x5)
	{
		const DWORD alphaPtr = R->EAX();
		const DWORD shapePtr = R->EDI();
		const DWORD pThis = R->ECX();

		if (!alphaPtr || !shapePtr || !pThis)
			return 0;

		const int bottom = R->Stack<int>(0x10);
		const int left = R->Stack<int>(0x14);
		const int right = R->Stack<int>(0x18);
		const int top = R->Stack<int>(0x1C);
		const int shapeSkip = R->Stack<int>(0x20);
		const int alphaSkip = R->Stack<int>(0x2C);
		const int height = bottom - top;
		const int width = right - left;

		if (height <= 0 || width <= 0)
			return 0x421690;

		const uintptr_t alphaEnd = *Make_Pointer<uintptr_t>(pThis + 0x1C);
		const size_t alphaSize = *Make_Pointer<size_t>(pThis + 0x20);

		if (!alphaEnd || !alphaSize)
			return 0;

		FastAlphaShapeDraw16(
			reinterpret_cast<WORD*>(alphaPtr),
			reinterpret_cast<const unsigned char*>(shapePtr),
			width, height, shapeSkip, alphaSkip, alphaEnd, alphaSize,
			Make_Pointer<const unsigned char>(0x0088A118));
		return 0x421690;
	}

	// Skip the full infantry draw when the calculated draw height is non-positive.
	DEFINE_HOOK(0x5190EB, InfantryClass_DrawFast, 0x6)
	{
		if (!R->EBP() || !R->ESP())
			return 0;

		const int height = Method<QueryInt>(R->EBP(), 0x1C8)(R->EBP());

		if (height <= 0)
		{
			Write<Address>(R->ESP(), 0, 0x18);
			return 0x00519291u;
		}

		return 0;
	}

	struct IonSpan
	{
		std::uint16_t y, x0, x1;
	};

	// Cache decoded RLE spans for the ion blast sprite by lifetime/frame source.
	class IonBlastSpanCache
	{
		struct Frame
		{
			const signed char* Source = nullptr;
			IonSpan* Spans = nullptr;
			int Count = 0;
			int Capacity = 0;
		};

		Frame Frames[80]{};

		static bool Ensure(Frame& frame, int needed)
		{
			if (needed <= frame.Capacity)
				return true;

			int capacity = frame.Capacity ? frame.Capacity : 256;

			while (capacity < needed)
				capacity *= 2;

			IonSpan* spans = static_cast<IonSpan*>(std::realloc(frame.Spans, static_cast<size_t>(capacity) * sizeof(IonSpan)));

			if (!spans)
				return false;

			frame.Spans = spans;
			frame.Capacity = capacity;
			return true;
		}

	public:
		~IonBlastSpanCache()
		{
			for (auto& frame : Frames)
			{
				if (frame.Spans)
					std::free(frame.Spans);
			}
		}

		bool SpansFor(int lifetime, const signed char* src, const IonSpan*& outSpans, int& outCount)
		{
			outSpans = nullptr;
			outCount = 0;

			if (!src || static_cast<unsigned>(lifetime) >= 80u)
				return false;

			Frame& frame = Frames[lifetime];

			if (frame.Source == src)
			{
				outSpans = frame.Spans;
				outCount = frame.Count;
				return true;
			}

			frame.Source = nullptr;
			frame.Count = 0;

			if (frame.Spans)
			{
				std::free(frame.Spans);
				frame.Spans = nullptr;
				frame.Capacity = 0;
			}

			for (int y = 0; y < 256; ++y)
			{
				const signed char* row = src + y * 512;
				int x = 0;

				while (x < 512)
				{
					while (x < 512 && row[x] <= 0)
						++x;

					const int start = x;

					while (x < 512 && row[x] > 0)
						++x;

					if (start < x)
					{
						if (!Ensure(frame, frame.Count + 1))
							return false;

						frame.Spans[frame.Count++] = {
							static_cast<std::uint16_t>(y),
							static_cast<std::uint16_t>(start),
							static_cast<std::uint16_t>(x)
						};
					}
				}
			}

			frame.Source = src;
			outSpans = frame.Spans;
			outCount = frame.Count;
			return true;
		}
	};

	// Per-frame dedup set for ion blast sprite fragments.
	class IonBlastDedupSet
	{
		struct Slot
		{
			unsigned Stamp = 0;
			int Life = 0, X = 0, Y = 0;
		};

		Slot* Slots = nullptr;
		unsigned Stamp = 1;

		bool EnsureSlots()
		{
			if (Slots)
				return true;

			Slots = static_cast<Slot*>(std::calloc(256u, sizeof(Slot)));
			return Slots != nullptr;
		}

	public:
		~IonBlastDedupSet()
		{
			if (Slots)
				std::free(Slots);
		}

		void BeginFrame()
		{
			if (++Stamp == 0)
			{
				if (Slots)
				{
					for (unsigned i = 0; i < 256u; ++i)
						Slots[i] = {};
				}

				Stamp = 1;
			}
		}

		bool SeenOrInsert(int lifetime, int px, int py)
		{
			if (!EnsureSlots())
				return false;

			const int x = px >> 4, y = py >> 4;
			const unsigned h = static_cast<unsigned>(x) * 73u ^ static_cast<unsigned>(y) * 151u
				^ static_cast<unsigned>(lifetime) * 37u;

			for (unsigned i = 0; i < 256; ++i)
			{
				auto& slot = Slots[(h + i) & 255u];

				if (slot.Stamp != Stamp)
				{
					slot = { Stamp, lifetime, x, y };
					return false;
				}

				if (slot.Life == lifetime && slot.X == x && slot.Y == y)
					return true;
			}

			return false;
		}
	};

	// Serial ion blast renderer with cached RLE spans and per-frame dedup.
	DEFINE_HOOK(0x53D8B6, IonBlastClass_DrawAll_Fast, 0x5)
	{
		constexpr unsigned Done = 0x0053D8D3u;

		if (Read<int>(0x00A8EB78) != 2)
			return Done;

		const int count = Read<int>(0x00AA0128);
		const Address* items = Read<const Address*>(0x00AA011C);

		if (count <= 0 || !items)
			return Done;

		const Address logical = Read<Address>(0x00887314);
		const Address tactical = Read<Address>(0x00887324);
		const Address zbuf = Read<Address>(0x00887644);

		if (!logical || !tactical || !zbuf || Method<QueryInt>(logical, 0x70)(logical) != 2)
			return 0;

		const int surfW = Method<QueryInt>(logical, 0x7C)(logical);
		const int surfH = Method<QueryInt>(logical, 0x80)(logical);
		const int stride = Method<QueryInt>(logical, 0x74)(logical);

		if (surfW <= 0 || surfH <= 0 || stride / 2 < surfW
			|| static_cast<std::int64_t>(stride) * surfH > 0x7FFFFFFF)
		{
			return 0;
		}

		using LockFn = void*(__thiscall*)(Address, int, int);
		using UnlockFn = bool(__thiscall*)(Address);
		auto* basePtr = static_cast<unsigned char*>(Method<LockFn>(logical, 0x5C)(logical, 0, 0));

		if (!basePtr)
			return 0;

		struct UnlockGuard
		{
			Address Surface;
			~UnlockGuard() { Method<UnlockFn>(Surface, 0x60)(Surface); }
		} guard{ logical };

		const BoxRect dclip = IntersectRect({ 0, 0, surfW, surfH },
			{ Read<int>(0x00886FA0), Read<int>(0x00886FA4),
			  Read<int>(0x00886FA8), Read<int>(0x00886FAC) - 7 });

		if (!dclip.Valid())
			return Done;

		auto* const baseU16 = reinterpret_cast<std::uint16_t*>(basePtr);
		const std::ptrdiff_t totalU16 = (static_cast<std::ptrdiff_t>(stride) * surfH) / 2;
		const int* lut = reinterpret_cast<const int*>(0x00A9FAE8);
		const std::uint16_t zScroll = Read<std::uint16_t>(zbuf, 0x24);
		const int zBw = Read<int>(zbuf, 0x28);
		const Address zEnd = Read<Address>(zbuf, 0x1C);

		if (zBw <= 0 || !zEnd)
			return 0;

		using CoordToPixelFn = bool(__thiscall*)(Address, Address, int*);
		using ZLeptonToPixelFn = int(__fastcall*)(int);
		using ZBufOffsetFn = Address(__thiscall*)(Address, int, int);
		const auto offset = reinterpret_cast<ZBufOffsetFn>(0x007BD130);

		static IonBlastSpanCache SpanCache;
		static IonBlastDedupSet Dedup;
		Dedup.BeginFrame();

		for (int i = count - 1; i >= 0; --i)
		{
			const Address blast = items[i];

			if (!blast)
				continue;

			const int life = Read<int>(blast, 0x0C);

			if (static_cast<unsigned>(life) >= 80u)
				continue;

			int pt[2]{};

			if (!reinterpret_cast<CoordToPixelFn>(0x006D2140)(tactical, blast, pt))
				continue;

			if (count > 12 && Dedup.SeenOrInsert(life, pt[0], pt[1]))
				continue;

			const Address bsurf = Read<Address>(0x00A9FFC8, static_cast<unsigned>(life) * 4u);

			if (!bsurf || Read<Address>(bsurf) != 0x007E2070 || Read<int>(bsurf, 4) != 512
				|| Read<int>(bsurf, 8) != 256 || Read<int>(bsurf, 0x10) != 1)
			{
				continue;
			}

			const signed char* srcBuf = Read<const signed char*>(bsurf, 0x14);

			if (!srcBuf)
				continue;

			BoxRect drect{ pt[0] - 256, pt[1] - 128, 512, 256 };
			BoxRect srect{ 0, 0, 512, 256 };

			if (!BlitClip(drect, dclip, srect, { 0, 0, 512, 256 }))
				continue;

			const int depthZ = reinterpret_cast<ZLeptonToPixelFn>(0x006D20E0)(Read<int>(blast, 8));
			const std::uint16_t drawZ0 = static_cast<std::uint16_t>(
				zScroll - static_cast<std::uint16_t>(depthZ)
				- static_cast<std::uint16_t>(drect.y) - 3u);
			const Address zBaseAddr = offset(zbuf, 0, drect.y);
			const bool fastZ = zBaseAddr && zBaseAddr
				+ (static_cast<std::uint64_t>(surfW) + static_cast<std::uint64_t>(srect.height + 1) * zBw) * 2u < zEnd;
			const IonSpan* spans = nullptr;
			int spanCount = 0;

			if (!SpanCache.SpansFor(life, srcBuf, spans, spanCount) || !spans)
				continue;

			for (int s = 0; s < spanCount; ++s)
			{
				const auto& span = spans[s];

				if (span.y < srect.y)
					continue;

				if (span.y >= srect.y + srect.height)
					break;

				const int sx0 = span.x0 > srect.x ? span.x0 : srect.x;
				const int sx1 = span.x1 < srect.x + srect.width ? span.x1 : srect.x + srect.width;

				if (sx0 >= sx1)
					continue;

				const int ry = span.y - srect.y;
				const std::uint16_t drawZ = static_cast<std::uint16_t>(drawZ0 - ry);
				auto* drow = reinterpret_cast<std::uint16_t*>(basePtr
					+ static_cast<std::ptrdiff_t>(dclip.y + drect.y + ry) * stride) + dclip.x + drect.x;
				const signed char* srow = srcBuf + static_cast<std::size_t>(span.y) * 512u;
				const std::uint16_t* zrow = fastZ ? reinterpret_cast<const std::uint16_t*>(zBaseAddr)
					+ static_cast<std::ptrdiff_t>(ry) * zBw + drect.x : nullptr;

				for (int sx = sx0; sx < sx1; ++sx)
				{
					const int rx = sx - srect.x;
					const int idx = srow[sx];

					if (idx <= 0)
						continue;

					const std::uint16_t* zp = zrow ? zrow + rx : reinterpret_cast<const std::uint16_t*>(
						offset(zbuf, drect.x + rx, drect.y + ry));

					if (zp && *zp > drawZ)
					{
						const std::ptrdiff_t srcOff = (drow + rx - baseU16) + lut[idx];

						if (srcOff >= 0 && srcOff < totalU16)
							drow[rx] = baseU16[srcOff];
					}
				}
			}
		}

		return Done;
	}

	BoxRect UnionBoxRect(const BoxRect& rect1, const BoxRect& rect2)
	{
		if (rect1.Valid())
		{
			if (rect2.Valid())
			{
				BoxRect res = rect1;

				if (res.x > rect2.x)
				{
					res.width += res.x - rect2.x;
					res.x = rect2.x;
				}

				if (res.y > rect2.y)
				{
					res.height += res.y - rect2.y;
					res.y = rect2.y;
				}

				if (res.x + res.width < rect2.x + rect2.width)
					res.width = (rect2.x + rect2.width - res.x) + 1;

				if (res.y + res.height < rect2.y + rect2.height)
					res.height = (rect2.y + rect2.height - res.y) + 1;

				return res;
			}

			return rect1;
		}

		return rect2;
	}

	bool RetailTechnoTable(Address object)
	{
		const Address table = Read<Address>(object);
		return table >= 0x7E1608 && table <= 0x811074 - 0x3FC;
	}

	// MMX_Brighten_565 (0x7DF280): the original spills the light byte to the stack
	// and reads it back as a qword for each pixel. Keep the table arithmetic and
	// skip sixteen-pixel stretches where the spotlight mask is all zero.
	static inline unsigned int BrightenChannel(unsigned int channel, unsigned int light)
	{
		const unsigned int value = ((channel * light) >> 8) + channel;
		return (value < 255u ? value : 255u) >> 2;
	}

	static void __cdecl Brighten565Fast(const BYTE* pSrc, WORD* pDst, int srcPitch, int dstPitch,
		int width, int height, const DWORD* pTable)
	{
		const __m128i zero = _mm_setzero_si128();

		do
		{
			const BYTE* pLight = pSrc;
			WORD* pPixel = pDst;
			int remaining = width;

			do
			{
				if (remaining >= 16
					&& _mm_movemask_epi8(_mm_cmpeq_epi8(
						_mm_loadu_si128(reinterpret_cast<const __m128i*>(pLight)), zero)) == 0xFFFF)
				{
					pLight += 16;
					pPixel += 16;
					remaining -= 16;
					continue;
				}

				if (const unsigned int light = *pLight)
				{
					const DWORD channels = pTable[*pPixel];
					const unsigned int blue = BrightenChannel(channels & 0xFFu, light);
					const unsigned int green = BrightenChannel((channels >> 8) & 0xFFu, light);
					const unsigned int red = BrightenChannel((channels >> 16) & 0xFFu, light);
					*pPixel = static_cast<WORD>((blue >> 1) | (green << 5) | ((red << 10) & 0xF800u));
				}

				++pLight;
				++pPixel;
				--remaining;
			}
			while (remaining > 0);

			pSrc += srcPitch;
			pDst = reinterpret_cast<WORD*>(reinterpret_cast<BYTE*>(pDst) + dstPitch);
		}
		while (--height);
	}

	DEFINE_FUNCTION_JUMP(LJMP, 0x7DF280, Brighten565Fast);

	// IsometricTileTypeClass::Draw_Tile (0x547CF0), the lit depth-tested row loop
	// (0x548D03-0x548E99): keep the retail per-pixel depth test, shade lookup,
	// destination write and global state updates, but run the row loop in locals
	// with next-row prefetching instead of reloading the globals every pixel.
	static inline void PrefetchRow(std::uintptr_t start, std::uint32_t pixels)
	{
		constexpr std::uintptr_t CacheLine = 64;
		const std::uintptr_t end = start + pixels * 2;

		for (std::uintptr_t line = start & ~(CacheLine - 1); line < end; line += CacheLine)
			_mm_prefetch(reinterpret_cast<const char*>(line), _MM_HINT_T0);
	}

	template <typename T>
	static T& TileBlitGlobal(std::uintptr_t address)
	{
		return *reinterpret_cast<T*>(address);
	}

	static auto& TileSource = TileBlitGlobal<std::uint8_t*>(0xAA10B8);
	static auto& TileDepthSource = TileBlitGlobal<std::uint8_t*>(0xAA10BC);
	static auto& TilePalette = TileBlitGlobal<std::uint16_t*>(0xAA10C0);
	static auto& TileDepth = TileBlitGlobal<std::uint16_t*>(0xAA10C4);
	static auto& TileIntensity = TileBlitGlobal<std::uint16_t*>(0xAA10C8);
	static auto& TileDest = TileBlitGlobal<std::uint16_t*>(0xAA10CC);
	static auto& TileShades = TileBlitGlobal<std::uint16_t*>(0xAA10D0);
	static auto& TileRowOffsets = TileBlitGlobal<std::uint8_t*>(0xAA10D4);
	static auto& TileRowStarts = TileBlitGlobal<std::uint8_t*>(0xAA10D8);
	static auto& TileRowLengths = TileBlitGlobal<std::uint8_t*>(0xAA10DC);
	static auto& TileSourceBase = TileBlitGlobal<std::uint8_t*>(0xAA10E0);
	static auto& TileDepthSourceBase = TileBlitGlobal<std::uintptr_t>(0xAA10E4);
	static auto& TileDestRow = TileBlitGlobal<std::uintptr_t>(0xAA10E8);
	static auto& TileDepthRow = TileBlitGlobal<std::uintptr_t>(0xAA10EC);
	static auto& TileIntensityRow = TileBlitGlobal<std::uintptr_t>(0xAA10F0);
	static auto& TileRowCount = TileBlitGlobal<int>(0xAA10F8);
	static auto& TileDepthBase = TileBlitGlobal<std::uint32_t>(0xAA1104);
	static auto& TileDepthPitch = TileBlitGlobal<int>(0xAA1108);
	static auto& TileIntensityPitch = TileBlitGlobal<int>(0xAA110C);
	static auto& TileDestPitch = TileBlitGlobal<int>(0xAA1110);

	DEFINE_HOOK(0x548D03, IsometricTileTypeClass_DrawTile_LitDepthRows_Fast, 0xA)
	{
		enum { Done = 0x54911E };

		int rows = static_cast<int>(R->EBX());

		if (rows <= 0)
		{
			R->EDI(0);
			return Done;
		}

		std::uintptr_t destRow = reinterpret_cast<std::uintptr_t>(TileDest);
		std::uintptr_t depthRow = R->ECX();
		std::uintptr_t intensityRow = R->EAX();
		std::uintptr_t lengths = 0;
		int row = 0;

		do
		{
			const std::uint32_t offset = *reinterpret_cast<const std::uint16_t*>(TileRowOffsets);
			const std::uint8_t* pSource = TileSourceBase + offset;
			const std::uint8_t* pDepthSource = reinterpret_cast<const std::uint8_t*>(offset + TileDepthSourceBase);
			const std::uint32_t start = static_cast<std::uint32_t>(*TileRowStarts) * 2;
			TileDestRow = destRow;
			TileDepthRow = depthRow;
			TileIntensityRow = intensityRow;

			std::uint16_t* pDest = reinterpret_cast<std::uint16_t*>(destRow + start);
			std::uint16_t* pDepth = reinterpret_cast<std::uint16_t*>(depthRow + start);
			const std::uint16_t* pIntensity = reinterpret_cast<const std::uint16_t*>(intensityRow + start);
			const std::uint32_t count = *TileRowLengths;

			if (count)
			{
				PrefetchRow(depthRow + TileDepthPitch * 2 + start, count);
				PrefetchRow(intensityRow + TileIntensityPitch * 2 + start, count);
				PrefetchRow(destRow + TileDestPitch + start, count);

				const std::uint16_t* const pPalette = TilePalette;
				const std::uint16_t* const pShades = TileShades;
				const std::uint32_t depthBase = TileDepthBase;
				std::uint32_t lastIntensity = 0x10000;
				std::uint32_t shade = 0;
				bool drew = false;

				for (std::uint32_t i = 0; i < count; ++i)
				{
					const std::uint16_t z = static_cast<std::uint16_t>(pDepthSource[i] + depthBase);

					if (pDepth[i] >= z)
					{
						pDepth[i] = z;
						const std::uint32_t level = pIntensity[i];

						if (level != lastIntensity)
						{
							lastIntensity = level;
							shade = pShades[level];
						}

						pDest[i] = pPalette[shade | pSource[i]];
						drew = true;
					}
				}

				if (drew)
					rows = TileRowCount;

				TileSource = const_cast<std::uint8_t*>(pSource) + count;
				TileDepthSource = const_cast<std::uint8_t*>(pDepthSource) + count;
			}
			else
			{
				TileSource = const_cast<std::uint8_t*>(pSource);
				TileDepthSource = const_cast<std::uint8_t*>(pDepthSource);
			}

			destRow = TileDestRow + TileDestPitch;
			depthRow = TileDepthRow + TileDepthPitch * 2;
			intensityRow = TileIntensityRow + TileIntensityPitch * 2;
			TileRowOffsets += 0x78;
			TileRowStarts += 0x3C;
			TileRowLengths += 0x3C;
			lengths = reinterpret_cast<std::uintptr_t>(TileRowLengths);
			++row;
		}
		while (row < rows);

		TileDest = reinterpret_cast<std::uint16_t*>(destRow);
		TileDepth = reinterpret_cast<std::uint16_t*>(depthRow);
		TileIntensity = reinterpret_cast<std::uint16_t*>(intensityRow);

		R->EAX(intensityRow);
		R->ECX(depthRow);
		R->EDX(0x3C);
		R->EBX(rows);
		R->ESI(destRow);
		R->EDI(row);
		R->EBP(lengths);
		return Done;
	}

	struct VoxelPoseEntry
	{
		const unsigned char* Packed = nullptr;
		int Width = 0;
		int Height = 0;
		std::uint64_t Epoch = 0;
		unsigned char* Decoded = nullptr;
		int DecodedSize = 0;
	};

	// Cache decoded voxel pose frames keyed by source data and epoch.
	class VoxelPoseCache
	{
		static constexpr unsigned Slots = 2048;

		VoxelPoseEntry* Entries = nullptr;
		std::uint64_t Generation = 1;
		std::uint64_t LastExternalEpoch = 0;
		bool HasExternalEpoch = false;
		const unsigned char* LastBuf = nullptr;
		const unsigned char* LastCur = nullptr;

		static std::uint16_t RowBytes(const unsigned char* row)
		{
			std::uint16_t bytes = 0;
			std::memcpy(&bytes, row, sizeof(bytes));
			return bytes;
		}

		bool EnsureEntries()
		{
			if (Entries)
				return true;

			Entries = static_cast<VoxelPoseEntry*>(std::calloc(Slots, sizeof(VoxelPoseEntry)));
			return Entries != nullptr;
		}

	public:
		~VoxelPoseCache()
		{
			ClearDecoded();

			if (Entries)
				std::free(Entries);
		}

		void ClearDecoded()
		{
			if (!Entries)
				return;

			for (unsigned i = 0; i < Slots; ++i)
			{
				if (Entries[i].Decoded)
				{
					std::free(Entries[i].Decoded);
					Entries[i].Decoded = nullptr;
				}

				Entries[i].Packed = nullptr;
				Entries[i].Width = 0;
				Entries[i].Height = 0;
				Entries[i].Epoch = 0;
				Entries[i].DecodedSize = 0;
			}
		}

		void SyncArena(const unsigned char* buf, const unsigned char* cur, std::uint64_t externalEpoch)
		{
			bool invalidate = false;

			if (!HasExternalEpoch || externalEpoch != LastExternalEpoch)
			{
				if (HasExternalEpoch)
					invalidate = true;

				LastExternalEpoch = externalEpoch;
				HasExternalEpoch = true;
			}

			if (buf != LastBuf || (LastCur && cur < LastCur))
			{
				if (LastBuf != nullptr)
					invalidate = true;
			}

			if (invalidate)
			{
				++Generation;
				ClearDecoded();
			}

			LastBuf = buf;
			LastCur = cur;
		}

		const unsigned char* Decode(const unsigned char* packed, const unsigned char* arenaEnd, int width, int height)
		{
			if (!packed || width <= 0 || height <= 0 || static_cast<std::uint64_t>(width) * height > 65536u)
				return nullptr;

			if (arenaEnd && packed >= arenaEnd)
				return nullptr;

			if (!EnsureEntries())
				return nullptr;

			const auto key = reinterpret_cast<std::uintptr_t>(packed);
			VoxelPoseEntry& pose = Entries[((key >> 4) ^ (key >> 14)) & (Slots - 1u)];

			if (pose.Epoch != Generation || pose.Packed != packed || pose.Width != width || pose.Height != height)
			{
				if (pose.Decoded)
				{
					std::free(pose.Decoded);
					pose.Decoded = nullptr;
				}

				pose.Packed = packed;
				pose.Width = width;
				pose.Height = height;
				pose.Epoch = Generation;
				pose.DecodedSize = 0;
			}

			const int total = width * height;

			if (pose.DecodedSize == total && pose.Decoded)
				return pose.Decoded;

			if (pose.Decoded)
			{
				std::free(pose.Decoded);
				pose.Decoded = nullptr;
				pose.DecodedSize = 0;
			}

			unsigned char* out = static_cast<unsigned char*>(std::malloc(static_cast<size_t>(total)));

			if (!out)
				return nullptr;

			pose.Decoded = out;
			const unsigned char* row = packed;

			for (int y = 0; y < height; ++y)
			{
				if (arenaEnd && static_cast<std::size_t>(arenaEnd - row) < sizeof(std::uint16_t))
				{
					pose.DecodedSize = 0;
					return nullptr;
				}

				const int bytes = RowBytes(row);

				if (bytes < static_cast<int>(sizeof(std::uint16_t))
					|| (arenaEnd && static_cast<std::size_t>(arenaEnd - row) < static_cast<std::size_t>(bytes)))
				{
					pose.DecodedSize = 0;
					return nullptr;
				}

				const unsigned char* in = row + sizeof(std::uint16_t);
				const unsigned char* end = row + bytes;

				for (int x = 0; x < width;)
				{
					if (in == end)
					{
						pose.DecodedSize = 0;
						return nullptr;
					}

					const unsigned char val = *in++;

					if (val)
					{
						out[x++] = val;
					}
					else
					{
						if (in == end || *in == 0)
						{
							pose.DecodedSize = 0;
							return nullptr;
						}

						const int runValue = width - x;
						const unsigned char runByte = *in++;
						const int run = runByte < runValue ? runByte : runValue;
						std::memset(out + x, 0, static_cast<size_t>(run));
						x += run;
					}
				}

				out += width;
				row = end;
			}

			pose.DecodedSize = total;
			return pose.Decoded;
		}

		bool TryBlit(unsigned char* destBase, int destW, int destH, int destStride,
					 const BoxRect& clip, const BoxRect& destination,
					 const unsigned char* packed, const unsigned char* arenaEnd,
					 const unsigned char* translator)
		{
			if (!destBase || !translator || !packed || destW <= 0 || destH <= 0 || destStride < destW)
				return false;

			if (clip.x < 0 || clip.y < 0 || !clip.Valid()
				|| clip.width > destW - clip.x || clip.height > destH - clip.y)
			{
				return false;
			}

			if (!destination.Valid() || static_cast<std::uint64_t>(destination.width) * destination.height > 65536u
				|| destination.x < -1048576 || destination.x > 1048576
				|| destination.y < -1048576 || destination.y > 1048576)
			{
				return false;
			}

			BoxRect draw = destination;
			const BoxRect bounds{ 0, 0, destination.width, destination.height };
			BoxRect source = bounds;

			if (!BlitClip(draw, clip, source, bounds))
				return true;

			const unsigned char* pixels = Decode(packed, arenaEnd, bounds.width, bounds.height);

			if (!pixels)
				return false;

			pixels += static_cast<std::size_t>(source.y) * static_cast<std::size_t>(bounds.width) + source.x;
			unsigned char* out = destBase
				+ static_cast<std::size_t>(clip.y + draw.y) * static_cast<std::size_t>(destStride)
				+ static_cast<std::size_t>(clip.x + draw.x);

			for (int y = 0; y < source.height; ++y)
			{
				int x = 0;

				for (; x + 16 <= source.width; x += 16)
				{
					const __m128i chunk = _mm_loadu_si128(reinterpret_cast<const __m128i*>(pixels + x));
					const int zeros = _mm_movemask_epi8(_mm_cmpeq_epi8(chunk, _mm_setzero_si128()));

					if (zeros == 0xFFFF)
						continue;

					for (unsigned lanes = 0xFFFFu ^ static_cast<unsigned>(zeros); lanes; lanes &= lanes - 1)
					{
						const int i = x + FastCtz32(lanes);
						out[i] = translator[pixels[i]];
					}
				}

				for (; x < source.width; ++x)
				{
					if (pixels[x])
						out[x] = translator[pixels[x]];
				}

				out += destStride;
				pixels += bounds.width;
			}

			return true;
		}
	};

	struct BulletVoxelKey
	{
		std::uintptr_t Voxlib = 0;
		std::uintptr_t Motlib = 0;
		int Frame = 0;
		std::uint32_t MatrixWords[12]{};
		std::uint32_t LightWords[3]{};
		std::uint32_t CamHash = 0;
	};

	struct BulletVoxelSlot
	{
		BulletVoxelKey Key{};
		std::uint64_t Epoch = 0;
		int PointX = 0;
		int PointY = 0;
		int Width = 0;
		int Height = 0;
		unsigned char* Pixels = nullptr;
	};

	// Cache rendered bullet voxel sprites keyed by voxel/motion/frame/camera state.
	class BulletVoxelCache
	{
		static constexpr unsigned Slots = 2048;
		// Keep cached images in one four-megabyte pool and advance the image
		// generation when another record would overflow it, replacing one heap
		// allocation per cached key with a monotonic bump.
		static constexpr std::size_t PoolBytes = 4000000;

		BulletVoxelSlot* SlotsData = nullptr;
		unsigned char* Pool = nullptr;
		std::size_t PoolUsed = 0;
		std::uint64_t EpochCounter = 1;
		std::uint64_t ExternalEpoch = 0;

		static unsigned Rotl(unsigned value, int bits)
		{
			return (value << bits) | (value >> (32 - bits));
		}

		static unsigned Index(const BulletVoxelKey& key)
		{
			unsigned hash = static_cast<unsigned>(key.Voxlib) ^ Rotl(static_cast<unsigned>(key.Motlib), 13);

			auto mix = [&](std::uint32_t word)
			{
				hash = Rotl(hash ^ word, 7) * 16777619u;
			};

			mix(static_cast<unsigned>(key.Frame));

			for (unsigned i = 0; i < 12; ++i)
				mix(key.MatrixWords[i]);

			for (unsigned i = 0; i < 3; ++i)
				mix(key.LightWords[i]);

			mix(key.CamHash);
			return (hash ^ (hash >> 16)) & (Slots - 1u);
		}

		static bool KeyEqual(const BulletVoxelKey& a, const BulletVoxelKey& b)
		{
			if (a.Voxlib != b.Voxlib || a.Motlib != b.Motlib || a.Frame != b.Frame || a.CamHash != b.CamHash)
				return false;

			for (unsigned i = 0; i < 12; ++i)
			{
				if (a.MatrixWords[i] != b.MatrixWords[i])
					return false;
			}

			for (unsigned i = 0; i < 3; ++i)
			{
				if (a.LightWords[i] != b.LightWords[i])
					return false;
			}

			return true;
		}

		bool EnsureSlots()
		{
			if (SlotsData)
				return true;

			SlotsData = static_cast<BulletVoxelSlot*>(std::calloc(Slots, sizeof(BulletVoxelSlot)));
			return SlotsData != nullptr;
		}

		bool EnsurePool()
		{
			if (Pool)
				return true;

			Pool = static_cast<unsigned char*>(std::malloc(PoolBytes));
			return Pool != nullptr;
		}

		void ResetPool()
		{
			if (SlotsData)
				std::memset(SlotsData, 0, Slots * sizeof(BulletVoxelSlot));

			PoolUsed = 0;
			++EpochCounter;
		}

	public:
		~BulletVoxelCache()
		{
			if (Pool)
				std::free(Pool);

			if (SlotsData)
				std::free(SlotsData);
		}

		void SyncEpoch(std::uint64_t externalEpoch)
		{
			if (externalEpoch != ExternalEpoch)
			{
				ExternalEpoch = externalEpoch;
				ResetPool();
			}
		}

		void Reset()
		{
			ResetPool();
		}

		const BulletVoxelSlot* Find(const BulletVoxelKey& key) const
		{
			if (!SlotsData)
				return nullptr;

			const BulletVoxelSlot& slot = SlotsData[Index(key)];
			return slot.Epoch == EpochCounter && KeyEqual(slot.Key, key) ? &slot : nullptr;
		}

		bool Store(const BulletVoxelKey& key, int pointX, int pointY, const unsigned char* surfBuf,
				   int surfW, int surfH, int bx, int by, int bw, int bh)
		{
			if (!surfBuf || surfW <= 0 || surfH <= 0 || bx < 0 || by < 0 || bw <= 0 || bh <= 0
				|| bw > surfW - bx || bh > surfH - by || static_cast<std::uint64_t>(bw) * bh > 65536u
				|| static_cast<std::uint64_t>(surfW) * surfH > UINTPTR_MAX - reinterpret_cast<std::uintptr_t>(surfBuf))
			{
				return false;
			}

			if (!EnsureSlots() || !EnsurePool())
				return false;

			const unsigned slotIndex = Index(key);
			const int needed = bw * bh;

			if (static_cast<std::size_t>(needed) > PoolBytes)
				return false;

			if (PoolUsed + static_cast<std::size_t>(needed) > PoolBytes)
				ResetPool();

			BulletVoxelSlot& slot = SlotsData[slotIndex];
			slot.Pixels = Pool + PoolUsed;
			PoolUsed += static_cast<std::size_t>(needed);

			for (int y = 0; y < bh; ++y)
			{
				std::memcpy(slot.Pixels + static_cast<size_t>(y) * bw,
					surfBuf + static_cast<std::size_t>(by + y) * surfW + bx, static_cast<size_t>(bw));
			}

			slot.PointX = pointX;
			slot.PointY = pointY;
			slot.Width = bw;
			slot.Height = bh;
			slot.Key = key;
			slot.Epoch = EpochCounter;
			return true;
		}
	};

	static VoxelPoseCache VoxelPose;
	static BulletVoxelCache BulletVoxel;
	static std::uint64_t VoxelEpoch = 1;

	struct PendingBulletVoxel
	{
		BulletVoxelKey Key{};
		Address Bullet = 0;
		std::uint64_t Epoch = 0;
		bool Active = false;
	};

	static PendingBulletVoxel PendingBullet{};

	// Invalidate cached voxel poses when the engine's voxel arena changes.
	DEFINE_HOOK(0x5F99E0, VoxelCache_Reset_Epoch, 0x5)
	{
		++VoxelEpoch;
		VoxelPose.ClearDecoded();
		BulletVoxel.Reset();
		PendingBullet.Active = false;
		return 0;
	}

	// Fast voxel sprite blit from a cached decoded pose into the logical BSurface.
	DEFINE_HOOK(0x707480, TacticalClass_VoxelCacheBlit_Fast, 0x6)
	{
		if ((Read<unsigned>(R->ESP(), 0x10) & ~0x10u) != 0)
			return 0;

		const Address dest = Read<Address>(0x00887314);

		if (!dest || Read<Address>(dest) != 0x7E2070 || Read<int>(dest, 0x10) != 1)
			return 0;

		const int surfW = Read<int>(dest, 0x04);
		const int surfH = Read<int>(dest, 0x08);
		unsigned char* surfBuf = Read<unsigned char*>(dest, 0x14);

		if (surfW <= 0 || surfH <= 0 || !surfBuf)
			return 0;

		const Address self = R->ECX();

		if (!self || !RetailTechnoTable(self))
			return 0;

		const Address entryAddr = Read<Address>(R->ESP(), 0x04);
		const Address pointAddr = Read<Address>(R->ESP(), 0x08);
		const Address clipAddr = Read<Address>(R->ESP(), 0x0C);

		if (!entryAddr || !pointAddr || !clipAddr)
			return 0;

		const int ew = Read<std::uint16_t>(entryAddr, 4);
		const int eh = Read<std::uint16_t>(entryAddr, 6);
		const unsigned char* packed = Read<const unsigned char*>(entryAddr, 8);

		if (ew <= 0 || eh <= 0 || !packed || static_cast<std::uint64_t>(ew) * eh > 65536u)
			return 0;

		const unsigned char* voxBuf = Read<const unsigned char*>(0x00887464);
		const unsigned char* voxCur = Read<const unsigned char*>(0x00887468);

		if (!voxBuf || !voxCur || packed < voxBuf || packed >= voxCur)
			return 0;

		const int rtti = Method<QueryInt>(self, 0x2C)(self);
		const Address converter = (rtti == 1 && Read<unsigned char>(self, 0x6D3))
			? Read<Address>(0x00B1D140)
			: Method<QueryType>(self, 0x1E4)(self);

		if (!converter || Read<int>(converter, 0x04) != 1
			|| !Read<Address>(converter, 0x08) || !Read<Address>(converter, 0xD0))
		{
			return 0;
		}

		const unsigned char* translator = Read<const unsigned char*>(converter, 0x174);

		if (!translator)
			return 0;

		const int dx = static_cast<int>(Read<short>(entryAddr, 0)) + Read<int>(pointAddr, 0);
		const int dy = static_cast<int>(Read<short>(entryAddr, 2)) + Read<int>(pointAddr, 4);
		const BoxRect destRect{ dx, dy, ew, eh };
		const BoxRect clip = Read<BoxRect>(clipAddr);

		VoxelPose.SyncArena(voxBuf, voxCur, VoxelEpoch);

		if (!VoxelPose.TryBlit(surfBuf, surfW, surfH, surfW, clip, destRect, packed, voxCur, translator))
			return 0;

		if (rtti == 1)
			Write(0x00B1CFC0, UnionBoxRect(Read<BoxRect>(0x00B1CFC0), destRect));

		return 0x0070774Bu;
	}

	// Cache bullet voxel sprite renders and replay them while the pose/key/epoch match.
	DEFINE_HOOK(0x46B0C0, BulletClass_DrawVoxel_Fast, 0x6)
	{
		PendingBullet.Active = false;

		if (!R->ECX() || !R->ESP())
			return 0;

		const Address voxelData = Read<Address>(R->ESP(), 0x04);
		const Address transform = Read<Address>(R->ESP(), 0x08);
		const Address drawPoint = Read<Address>(R->ESP(), 0x0C);
		const Address clipRect = Read<Address>(R->ESP(), 0x10);

		if (!voxelData || !transform || !drawPoint || !clipRect)
			return 0;

		BulletVoxelKey key{};
		key.Voxlib = Read<Address>(voxelData);

		if (!key.Voxlib)
			return 0;

		key.Motlib = Read<Address>(voxelData, 4);
		key.Frame = Read<int>(R->ESP(), 0x14);
		std::memcpy(key.MatrixWords, reinterpret_cast<const void*>(transform), sizeof(key.MatrixWords));
		std::memcpy(key.LightWords, reinterpret_cast<const void*>(0x00887470), sizeof(key.LightWords));
		key.CamHash = 2166136261u;

		for (unsigned i = 0; i < sizeof(key.MatrixWords); ++i)
			key.CamHash = (key.CamHash ^ Read<unsigned char>(0x00887430, i)) * 16777619u;

		BulletVoxel.SyncEpoch(VoxelEpoch);
		const BulletVoxelSlot* hit = BulletVoxel.Find(key);

		if (!hit)
		{
			PendingBullet.Key = key;
			PendingBullet.Bullet = R->ECX();
			PendingBullet.Epoch = VoxelEpoch;
			PendingBullet.Active = true;
			return 0;
		}

		const Address btype = Read<Address>(R->ECX(), 0xAC);
		const Address schemes = Read<Address>(0x00B054D4);
		const Address logical = Read<Address>(0x00887314);

		if (!btype || !schemes || !logical)
			return 0;

		const int colorIdx = Read<int>(btype, 0x2D4);

		if (colorIdx < 0 || static_cast<unsigned>(colorIdx) > (UINTPTR_MAX - schemes) / 4u)
			return 0;

		const Address scheme = Read<Address>(schemes, static_cast<unsigned>(colorIdx) * 4u);
		const Address converter = scheme ? Read<Address>(scheme, 0x30C) : 0;

		if (!converter)
			return 0;

		const int flags = Read<int>(R->ESP(), 0x18);
		const int brightness = Read<int>(R->ESP(), 0x1C);
		const bool flat = Read<unsigned char>(btype, 0x2F7) != 0;
		const int extra = flat ? Read<int>(0x0081AF00) : 0;
		const int f = (flags & ~0x10) | (flat ? 0x2000 : 0);
		const int zgrad = flat ? 0 : 2;

		using BlitterFromFlagsFn = Address(__thiscall*)(Address, int);
		const Address blitter = reinterpret_cast<BlitterFromFlagsFn>(0x00490B90)(converter, f);

		if (!blitter)
			return 0;

		struct RetailBSurface
		{
			Address vtable;
			int width, height, lock_count, bpp;
			void* buf;
			int buf_size;
			unsigned char allocated, pad[3];
		} cachedSurf{
			0x007E2070, hit->Width, hit->Height, 0, 1,
			const_cast<unsigned char*>(hit->Pixels), hit->Width * hit->Height, 0, {}
		};

		const BoxRect srcRect{ 0, 0, hit->Width, hit->Height };
		struct Point2I { int x, y; } pt{
			hit->PointX + Read<int>(drawPoint),
			hit->PointY + Read<int>(drawPoint, 4)
		};

		using BlitBlockFn = void(__fastcall*)(Address, Address, Address, const BoxRect*, const Point2I*,
											  Address, Address, Address, int, int, int, unsigned short, int);
		reinterpret_cast<BlitBlockFn>(0x004AF2A0)(logical, converter, reinterpret_cast<Address>(&cachedSurf),
			&srcRect, &pt, clipRect, 0, blitter, extra, zgrad, brightness, 0, 0);
		return 0x0046B257u;
	}

	// Store the rendered bullet voxel frame into the cache for subsequent draws.
	DEFINE_HOOK(0x46B18C, BulletClass_DrawVoxel_StoreFast, 0x6)
	{
		if (!PendingBullet.Active)
			return 0;

		PendingBullet.Active = false;

		if (!R->ESP() || !R->EAX() || Read<Address>(R->ESP(), 0x10) != PendingBullet.Bullet
			|| PendingBullet.Epoch != VoxelEpoch)
		{
			return 0;
		}

		struct SurfaceRegion { int px, py, bx, by, bw, bh; };
		const auto region = Read<SurfaceRegion>(R->EAX());
		using GetSurfaceFn = Address(__cdecl*)();
		const Address surf = reinterpret_cast<GetSurfaceFn>(0x00753C70)();

		if (!surf || Read<Address>(surf) != 0x007E2070 || Read<int>(surf, 0x10) != 1)
			return 0;

		const int w = Read<int>(surf, 4), h = Read<int>(surf, 8);
		const int size = Read<int>(surf, 0x18);

		if (size > 0 && static_cast<std::int64_t>(w) * h > size)
			return 0;

		BulletVoxel.Store(PendingBullet.Key, region.px, region.py, Read<const unsigned char*>(surf, 0x14),
			w, h, region.bx, region.by, region.bw, region.bh);
		return 0;
	}

	struct FxOverdrawSlot
	{
		std::uint32_t Stamp;
		std::uintptr_t Source;
		std::uintptr_t Xlat;
		std::uintptr_t Dest;
		std::uint16_t Count;
	};

	// The overdraw limiter is only active during the object render pass and
	// only for blits targeting the current object pass surface.
	class FxOverdrawLimiter
	{
		static constexpr unsigned SlotCount = 4096;
		FxOverdrawSlot* Slots = nullptr;
		std::uint32_t Stamp = 1;
		unsigned char* PassBase = nullptr;
		int PassPitch = 0;
		int PassHeight = 0;
		bool PassActive = false;

		bool EnsureSlots()
		{
			if (Slots)
				return true;

			Slots = static_cast<FxOverdrawSlot*>(std::calloc(SlotCount, sizeof(FxOverdrawSlot)));
			return Slots != nullptr;
		}

	public:
		~FxOverdrawLimiter()
		{
			if (Slots)
				std::free(Slots);
		}

		void BeginFrame()
		{
			if (++Stamp == 0)
			{
				if (Slots)
					std::memset(Slots, 0, SlotCount * sizeof(FxOverdrawSlot));

				Stamp = 1;
			}
		}

		void BeginPass(Address surface)
		{
			BeginFrame();
			PassActive = false;
			PassBase = nullptr;
			PassPitch = 0;
			PassHeight = 0;

			CpuSurfaceView view;

			if (surface && LockedDSurface16(surface, view))
			{
				PassBase = view.base;
				PassPitch = view.pitch;
				PassHeight = view.height;
				PassActive = true;
			}
		}

		void EndPass()
		{
			PassActive = false;
			PassBase = nullptr;
			PassPitch = 0;
			PassHeight = 0;
		}

		bool Contains(const unsigned char* dbuffer, int dstride, int height) const
		{
			if (!PassActive || !PassBase || dstride <= 0 || height <= 0
				|| dstride != PassPitch || height > PassHeight || !dbuffer)
			{
				return false;
			}

			const std::uintptr_t dst = reinterpret_cast<std::uintptr_t>(dbuffer);
			const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(PassBase);

			if (dst < base)
				return false;

			const std::uintptr_t total = static_cast<std::uintptr_t>(PassPitch) * static_cast<std::uintptr_t>(PassHeight);

			if (dst - base >= total)
				return false;

			const int y0 = static_cast<int>((dst - base) / static_cast<std::uintptr_t>(dstride));
			return y0 <= PassHeight - height;
		}

		bool ShouldSkip(std::uintptr_t source, std::uintptr_t xlat, std::uintptr_t dest, std::uint16_t maxLayers = 6)
		{
			if (!EnsureSlots())
				return false;

			const std::uint32_t source32 = static_cast<std::uint32_t>(source);
			const std::uint32_t xlat32 = static_cast<std::uint32_t>(xlat);
			const std::uint32_t rotatedXlat = (xlat32 << 13) | (xlat32 >> 19);
			std::uint32_t hash = source32 ^ rotatedXlat;
			hash = (hash ^ static_cast<std::uint32_t>(dest)) * 16777619u;
			hash ^= hash >> 16;

			for (unsigned probe = 0; probe < 4; ++probe)
			{
				FxOverdrawSlot& slot = Slots[(hash + probe) & (SlotCount - 1)];

				if (slot.Stamp != Stamp)
				{
					slot.Stamp = Stamp;
					slot.Source = source;
					slot.Xlat = xlat;
					slot.Dest = dest;
					slot.Count = 0;
				}
				else if (slot.Source != source || slot.Xlat != xlat || slot.Dest != dest)
				{
					continue;
				}

				if (slot.Count >= maxLayers)
					return true;

				++slot.Count;
				return false;
			}

			return false;
		}
	};

	static FxOverdrawLimiter FxDedup;

	// Begin of the tactical object render pass; enables FxOverdraw dedup only
	// when rendering directly into the active composite surface.
	DEFINE_HOOK(0x6D8DB0, TacticalClass_BeginObjectPass_FxOverdrawDedup, 0x6)
	{
		const Address composite = Read<Address>(0x0088730C);
		const Address logical = Read<Address>(0x00887314);
		FxDedup.BeginPass(composite && logical == composite ? composite : 0);
		return 0;
	}

	// End of the tactical object render pass; disables FxOverdraw dedup.
	DEFINE_HOOK(0x6D95AF, TacticalClass_FlushObjectPost_FxOverdrawDedup, 0x5)
	{
		FxDedup.EndPass();
		return 0;
	}

	static inline int RleSkipLeading(const unsigned char*& sptr, int count);

	// Fast 16bpp bit/RLE blitter primitives; the public entry points select a
	// compile-time encoding/color/depth specialization for the current blit op.
	template <class WritePixel>
	static inline void WriteEight(WritePixel write)
	{
		write(0); write(1); write(2); write(3);
		write(4); write(5); write(6); write(7);
	}

	enum class Encoding { Plain, Transparent, RLE };
	enum class Color { Translate, Darken, Alpha, FixedAlpha };
	enum class Depth { None, Read, Write };

	struct Buffer16
	{
		std::uint16_t* ptr;
		std::uintptr_t end;
		std::size_t bytes;

		bool Fits(int length) const
		{
			const auto start = reinterpret_cast<std::uintptr_t>(ptr);
			return start <= end && static_cast<std::size_t>(length) <= (end - start) / 2u;
		}

		void Advance(int count)
		{
			const auto remaining = end - reinterpret_cast<std::uintptr_t>(ptr);
			const auto step = static_cast<std::size_t>(count) * 2u;

			if (step < remaining)
			{
				ptr += count;
			}
			else
			{
				const auto extra = step - remaining;
				ptr = reinterpret_cast<std::uint16_t*>(end - bytes
					+ (extra < bytes ? extra : extra % bytes));
			}
		}
	};

	struct DepthRow
	{
		int minimum;
		Buffer16 buffer;
		const signed char* shape = nullptr;
	};

	struct AlphaRow
	{
		Buffer16 buffer;
		const std::uint16_t* lut;
		std::uint16_t tint = 0;
	};

	static inline __m128i Select8(__m128i pass, __m128i replacement, __m128i original)
	{
		return _mm_or_si128(_mm_and_si128(pass, replacement), _mm_andnot_si128(pass, original));
	}

	// Valid values are 25, 50 and 75; anything else is treated as 25.
	static inline std::uint16_t Lucent(std::uint16_t d, std::uint16_t s, std::uint16_t mask, int pct)
	{
		const int shift = pct == 50 ? 1 : 2;
		const int dest = (d >> shift) & mask, source = (s >> shift) & mask;

		if (pct == 50)
			return static_cast<std::uint16_t>(dest + source);

		if (pct == 75)
			return static_cast<std::uint16_t>(3 * dest + source);

		return static_cast<std::uint16_t>(dest + 3 * source);
	}

	static inline __m128i Lucent8(__m128i d, __m128i s, __m128i mask, int pct)
	{
		const __m128i dest = pct == 50
			? _mm_and_si128(_mm_srli_epi16(d, 1), mask)
			: _mm_and_si128(_mm_srli_epi16(d, 2), mask);
		const __m128i source = pct == 50
			? _mm_and_si128(_mm_srli_epi16(s, 1), mask)
			: _mm_and_si128(_mm_srli_epi16(s, 2), mask);
		const __m128i sum = _mm_add_epi16(dest, source);

		if (pct == 50)
			return sum;

		if (pct == 75)
			return _mm_add_epi16(sum, _mm_slli_epi16(dest, 1));

		return _mm_add_epi16(sum, _mm_slli_epi16(source, 1));
	}

	// Bit-exact variant of the RLE translucent patches from BlittersFix.cpp.
	static inline std::uint16_t Blend50Fixed(std::uint16_t a, std::uint16_t b)
	{
		return static_cast<std::uint16_t>((a | b) - (((a ^ b) & 0xF7DEu) >> 1));
	}

	static inline std::uint16_t LucentFixed(std::uint16_t d, std::uint16_t s, int pct)
	{
		const std::uint16_t t = Blend50Fixed(s, d);

		if (pct == 50)
			return t;

		if (pct == 75)
			return Blend50Fixed(t, d);

		return Blend50Fixed(s, t);
	}

	static inline __m128i Blend50Fixed8(__m128i a, __m128i b)
	{
		const __m128i mask = _mm_set1_epi16(static_cast<short>(0xF7DEu));
		const __m128i diff = _mm_and_si128(_mm_xor_si128(a, b), mask);
		return _mm_sub_epi16(_mm_or_si128(a, b), _mm_srli_epi16(diff, 1));
	}

	static inline __m128i LucentFixed8(__m128i d, __m128i s, int pct)
	{
		const __m128i t = Blend50Fixed8(s, d);

		if (pct == 50)
			return t;

		if (pct == 75)
			return Blend50Fixed8(t, d);

		return Blend50Fixed8(s, t);
	}

	static inline bool RleOpaque8(const unsigned char* src)
	{
		if (!src[0] || !src[1] || !src[2] || !src[3] || !src[4] || !src[5])
			return false;

		const __m128i s8 = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(src));
		return _mm_movemask_epi8(_mm_cmpeq_epi8(s8, _mm_setzero_si128())) == 0xFF00;
	}

	static inline __m128i ShapeDepth8(const signed char* zs, __m128i zminV)
	{
		const __m128i zs8 = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(zs));
		const __m128i zs16 = _mm_srai_epi16(_mm_unpacklo_epi8(_mm_setzero_si128(), zs8), 8);
		return _mm_sub_epi16(zminV, zs16);
	}

	template <Color Mode>
	static inline void Paint8(std::uint16_t* dst, const unsigned char* src, __m128i pass,
		const std::uint16_t* xlat, __m128i mask, const AlphaRow& alpha, int pct)
	{
		const int lanes = _mm_movemask_epi8(pass);

		if (!lanes)
			return;

		auto* out = reinterpret_cast<__m128i*>(dst);

		if constexpr (Mode == Color::Darken)
		{
			const __m128i d = _mm_loadu_si128(out);
			const __m128i dark = _mm_and_si128(_mm_srli_epi16(d, 1), mask);
			_mm_storeu_si128(out, Select8(pass, dark, d));
		}
		else
		{
			const auto* ab = alpha.buffer.ptr;
			bool zeroAlpha = false;
			unsigned base = 0;

			if constexpr (Mode != Color::Translate)
			{
				const __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(ab));
				zeroAlpha = _mm_movemask_epi8(_mm_cmpeq_epi16(a, _mm_setzero_si128())) == 0xFFFF;

				if (zeroAlpha)
					base = alpha.lut[0];
			}

			auto fetch = [&](int k) -> std::uint16_t
			{
				if constexpr (Mode == Color::Translate)
				{
					return xlat[src[k]];
				}
				else
				{
					auto color = xlat[src[k] | (zeroAlpha ? base : alpha.lut[ab[k]])];

					if constexpr (Mode == Color::Alpha)
						color |= alpha.tint;

					return color;
				}
			};

			if (lanes == 0xFFFF)
			{
				if (pct == 0)
				{
					WriteEight([&](int k) { dst[k] = fetch(k); });
				}
				else
				{
					const auto c0 = fetch(0), c1 = fetch(1), c2 = fetch(2), c3 = fetch(3);
					const auto c4 = fetch(4), c5 = fetch(5), c6 = fetch(6), c7 = fetch(7);
					const __m128i s = _mm_set_epi16(c7, c6, c5, c4, c3, c2, c1, c0);

					if constexpr (Mode == Color::FixedAlpha)
						_mm_storeu_si128(out, LucentFixed8(_mm_loadu_si128(out), s, pct));
					else
						_mm_storeu_si128(out, Lucent8(_mm_loadu_si128(out), s, mask, pct));
				}
			}
			else
			{
				[[maybe_unused]] const auto maskScalar = static_cast<std::uint16_t>(_mm_cvtsi128_si32(mask));

				for (unsigned bits = static_cast<unsigned>(lanes) & 0x5555u; bits; bits &= bits - 1)
				{
					const int k = FastCtz32(bits) >> 1;

					if (pct == 0)
						dst[k] = fetch(k);
					else if constexpr (Mode == Color::FixedAlpha)
						dst[k] = LucentFixed(dst[k], fetch(k), pct);
					else
						dst[k] = Lucent(dst[k], fetch(k), maskScalar, pct);
				}
			}
		}
	}

	template <Encoding Input, Color Mode, Depth Z = Depth::None>
	static inline void Draw16(std::uint16_t* dst, const unsigned char* src, int length, int leadskip,
		const std::uint16_t* xlat, std::uint16_t mask = 0, DepthRow z = {}, AlphaRow alpha = {}, int pct = 0)
	{
		constexpr bool rle = Input == Encoding::RLE;
		constexpr bool useZ = Z != Depth::None;
		constexpr bool useAlpha = Mode == Color::Alpha || Mode == Color::FixedAlpha;

		if (length <= 0)
			return;

		if constexpr (rle)
		{
			if (leadskip > 0)
			{
				const int extra = RleSkipLeading(src, leadskip);

				if (extra >= length)
					return;

				dst += extra;
				length -= extra;

				if constexpr (useZ)
					z.buffer.Advance(extra);

				if constexpr (useAlpha)
					alpha.buffer.Advance(extra);
			}
		}
		else if constexpr (useZ)
		{
			if (z.minimum >= 65535)
				return;
		}

		auto paint = [&](unsigned char v, int i)
		{
			int depth = z.minimum;

			if constexpr (useZ)
			{
				if constexpr (rle)
					depth -= int(z.shape[i]);

				if (depth >= int(z.buffer.ptr[i]))
					return;
			}

			if constexpr (Mode == Color::Darken)
			{
				dst[i] = static_cast<std::uint16_t>((dst[i] >> 1) & mask);
			}
			else
			{
				unsigned index = v;

				if constexpr (useAlpha)
					index |= alpha.lut[alpha.buffer.ptr[i]];

				auto color = xlat[index];

				if constexpr (Mode == Color::Alpha)
					color |= alpha.tint;

				if (pct != 0)
				{
					if constexpr (Mode == Color::FixedAlpha)
						color = LucentFixed(dst[i], color, pct);
					else
						color = Lucent(dst[i], color, mask, pct);
				}

				dst[i] = color;
			}

			if constexpr (Z == Depth::Write)
				z.buffer.ptr[i] = static_cast<std::uint16_t>(depth);
		};

		bool fits = true;

		if constexpr (useZ)
			fits = fits && z.buffer.Fits(length);

		if constexpr (useAlpha)
			fits = fits && alpha.buffer.Fits(length);

		if (!fits)
		{
			while (length > 0)
			{
				const unsigned char v = *src++;
				const int run = rle && !v ? *src++ : 1;

				if (v || Input == Encoding::Plain)
					paint(v, 0);

				if (run >= length)
					break;

				length -= run;
				dst += run;

				if constexpr (useZ)
					z.buffer.Advance(run);

				if constexpr (useZ && rle)
					z.shape += run;

				if constexpr (useAlpha)
					alpha.buffer.Advance(run);
			}

			return;
		}

		const bool vectorZ = !useZ || !rle || (z.minimum >= 128 && z.minimum <= 65407);
		const __m128i zero = _mm_setzero_si128();
		const __m128i full = _mm_set1_epi16(-1);
		const __m128i sign = _mm_set1_epi16(static_cast<short>(0x8000));
		const __m128i zmin = _mm_set1_epi16(static_cast<short>(z.minimum));
		const __m128i mask8 = _mm_set1_epi16(static_cast<short>(mask));

		for (int i = 0; i < length;)
		{
			if (length - i >= 8 && vectorZ && (!rle || RleOpaque8(src)))
			{
				const auto* block = src;
				src += 8;
				__m128i pass = full;

				if constexpr (Input == Encoding::Transparent)
				{
					const __m128i v = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(block));
					const __m128i empty = _mm_cmpeq_epi8(v, zero);

					if (_mm_movemask_epi8(empty) == 0xFFFF)
					{
						i += 8;
						continue;
					}

					pass = _mm_andnot_si128(_mm_unpacklo_epi8(empty, empty), full);
				}

				if constexpr (useZ)
				{
					auto* zb = reinterpret_cast<__m128i*>(z.buffer.ptr + i);
					__m128i depth = zmin;

					if constexpr (rle)
						depth = ShapeDepth8(z.shape + i, zmin);

					const __m128i old = _mm_loadu_si128(zb);

					bool compareCloser = true;

					if constexpr (!rle)
						compareCloser = z.minimum >= 0;

					if (compareCloser)
					{
						const __m128i closer = _mm_cmpgt_epi16(
							_mm_xor_si128(old, sign), _mm_xor_si128(depth, sign));
						pass = _mm_and_si128(pass, closer);
					}

					if constexpr (Z == Depth::Write)
						_mm_storeu_si128(zb, Select8(pass, depth, old));
				}

				auto row = alpha;

				if constexpr (useAlpha)
					row.buffer.ptr += i;

				Paint8<Mode>(dst + i, block, pass, xlat, mask8, row, pct);
				i += 8;
			}
			else
			{
				const unsigned char v = *src++;

				if constexpr (rle)
				{
					if (!v)
					{
						const int run = *src++;

						if (run >= length - i)
							break;

						i += run;
						continue;
					}
				}

				if (v || Input == Encoding::Plain)
					paint(v, i);

				++i;
			}
		}
	}

	inline const std::uint16_t* RetailAlphaRow(const std::uint16_t* alphaBase, int alphaLevel)
	{
		int lvl = alphaLevel <= 0 ? 0 : ((alphaLevel * 261) >> 11);
		if (lvl > 254)
			lvl = 254;

		return alphaBase + static_cast<std::size_t>(lvl) * 256u;
	}

	static inline int RleSkipLeading(const unsigned char*& sptr, int count)
	{
		while (count > 0)
		{
			const unsigned char v = *sptr++;

			if (v == 0)
				count -= *sptr++;
			else
				--count;
		}

		return -count;
	}

	inline std::uint16_t* WrapBlit16(std::uint16_t* p, std::uintptr_t endAddr, std::size_t byteSize)
	{
		if (reinterpret_cast<std::uintptr_t>(p) >= endAddr)
			p = reinterpret_cast<std::uint16_t*>(reinterpret_cast<std::uintptr_t>(p) - byteSize);

		return p;
	}

	inline void FastBlitPlainXlat16(std::uint16_t* dst, const unsigned char* src, int length, const std::uint16_t* xlat)
	{
		Draw16<Encoding::Plain, Color::Translate>(dst, src, length, 0, xlat);
	}

	inline void FastBlitTransXlat16(std::uint16_t* dst, const unsigned char* src, int length, const std::uint16_t* xlat)
	{
		Draw16<Encoding::Transparent, Color::Translate>(dst, src, length, 0, xlat);
	}

	inline void FastBlitTransDarken16(std::uint16_t* dst, const unsigned char* src, int length, std::uint16_t mask)
	{
		Draw16<Encoding::Transparent, Color::Darken>(dst, src, length, 0, nullptr, mask);
	}

	inline void FastBlitTransXlatZRead16(std::uint16_t* dst, const unsigned char* src, int length,
		int zMin, std::uint16_t* zb, std::uintptr_t zEnd, std::size_t zSize, const std::uint16_t* xlat)
	{
		Draw16<Encoding::Transparent, Color::Translate, Depth::Read>(
			dst, src, length, 0, xlat, 0, { zMin, { zb, zEnd, zSize } });
	}

	inline void FastBlitTransDarkenZRead16(std::uint16_t* dst, const unsigned char* src, int length,
		int zMin, std::uint16_t* zb, std::uintptr_t zEnd, std::size_t zSize, std::uint16_t mask)
	{
		Draw16<Encoding::Transparent, Color::Darken, Depth::Read>(
			dst, src, length, 0, nullptr, mask, { zMin, { zb, zEnd, zSize } });
	}

	inline void FastBlitTransXlatAlphaZRead16(std::uint16_t* dst, const unsigned char* src, int length,
		int zMin, std::uint16_t* zb, std::uint16_t* ab,
		std::uintptr_t zEnd, std::size_t zSize, std::uintptr_t aEnd, std::size_t aSize,
		const std::uint16_t* xlat, const std::uint16_t* aLUT, std::uint16_t tint = 0)
	{
		const DepthRow z{ zMin, { zb, zEnd, zSize } };
		const AlphaRow alpha{ { ab, aEnd, aSize }, aLUT, tint };

		Draw16<Encoding::Transparent, Color::Alpha, Depth::Read>(dst, src, length, 0, xlat, 0, z, alpha);
	}

	inline void FastBlitTransXlatAlphaZReadWrite16(std::uint16_t* dst, const unsigned char* src, int length,
		int zMin, std::uint16_t* zb, std::uint16_t* ab,
		std::uintptr_t zEnd, std::size_t zSize, std::uintptr_t aEnd, std::size_t aSize,
		const std::uint16_t* xlat, const std::uint16_t* aLUT)
	{
		Draw16<Encoding::Transparent, Color::Alpha, Depth::Write>(
			dst, src, length, 0, xlat, 0, { zMin, { zb, zEnd, zSize } }, { { ab, aEnd, aSize }, aLUT });
	}

	inline void FastBlitTransLucentAlphaZRead16(std::uint16_t* dst, const unsigned char* src, int length,
		int zMin, std::uint16_t* zb, std::uint16_t* ab,
		std::uintptr_t zEnd, std::size_t zSize, std::uintptr_t aEnd, std::size_t aSize,
		const std::uint16_t* xlat, const std::uint16_t* aLUT, std::uint16_t mask, int pct)
	{
		Draw16<Encoding::Transparent, Color::Alpha, Depth::Read>(
			dst, src, length, 0, xlat, mask, { zMin, { zb, zEnd, zSize } }, { { ab, aEnd, aSize }, aLUT }, pct);
	}

	inline void FastRLEBlitTransXlat16(std::uint16_t* dst, const unsigned char* src, int length,
		int leadskip, const std::uint16_t* xlat)
	{
		Draw16<Encoding::RLE, Color::Translate>(dst, src, length, leadskip, xlat);
	}

	inline void FastRLEBlitTransDarken16(std::uint16_t* dst, const unsigned char* src, int length,
		int leadskip, std::uint16_t mask)
	{
		Draw16<Encoding::RLE, Color::Darken>(dst, src, length, leadskip, nullptr, mask);
	}

	inline void FastRLEBlitTransLucent16(std::uint16_t* dst, const unsigned char* src, int length,
		int leadskip, const std::uint16_t* xlat, std::uint16_t mask, int pct)
	{
		Draw16<Encoding::RLE, Color::Translate>(dst, src, length, leadskip, xlat, mask, {}, {}, pct);
	}

	inline void FastRLEBlitTransXlatZRead16(std::uint16_t* dst, const unsigned char* src, int length,
		int leadskip, int zMin, std::uint16_t* zb, std::uintptr_t zEnd, std::size_t zSize,
		const signed char* zs, const std::uint16_t* xlat)
	{
		Draw16<Encoding::RLE, Color::Translate, Depth::Read>(
			dst, src, length, leadskip, xlat, 0, { zMin, { zb, zEnd, zSize }, zs });
	}

	inline void FastRLEBlitTransDarkenZRead16(std::uint16_t* dst, const unsigned char* src, int length,
		int leadskip, int zMin, std::uint16_t* zb, std::uintptr_t zEnd, std::size_t zSize,
		const signed char* zs, std::uint16_t mask)
	{
		Draw16<Encoding::RLE, Color::Darken, Depth::Read>(
			dst, src, length, leadskip, nullptr, mask, { zMin, { zb, zEnd, zSize }, zs });
	}

	inline void FastRLEBlitTransLucentZRead16(std::uint16_t* dst, const unsigned char* src, int length,
		int leadskip, int zMin, std::uint16_t* zb, std::uintptr_t zEnd, std::size_t zSize,
		const signed char* zs, const std::uint16_t* xlat, std::uint16_t mask, int pct)
	{
		Draw16<Encoding::RLE, Color::Translate, Depth::Read>(
			dst, src, length, leadskip, xlat, mask, { zMin, { zb, zEnd, zSize }, zs }, {}, pct);
	}

	inline void FastRLEBlitTransXlatAlpha16(std::uint16_t* dst, const unsigned char* src, int length,
		int leadskip, std::uint16_t* ab, std::uintptr_t aEnd, std::size_t aSize,
		const std::uint16_t* xlat, const std::uint16_t* aLUT)
	{
		Draw16<Encoding::RLE, Color::Alpha>(dst, src, length, leadskip, xlat, 0, {}, { { ab, aEnd, aSize }, aLUT });
	}

	inline void FastRLEBlitTransLucentAlpha16(std::uint16_t* dst, const unsigned char* src, int length,
		int leadskip, std::uint16_t* ab, std::uintptr_t aEnd, std::size_t aSize,
		const std::uint16_t* xlat, const std::uint16_t* aLUT, std::uint16_t mask, int pct)
	{
		Draw16<Encoding::RLE, Color::Alpha, Depth::None>(
			dst, src, length, leadskip, xlat, mask, {}, { { ab, aEnd, aSize }, aLUT }, pct);
	}

	inline void FastRLEBlitTransXlatAlphaZRead16(std::uint16_t* dst, const unsigned char* src, int length,
		int leadskip, int zMin, std::uint16_t* zb, std::uint16_t* ab,
		std::uintptr_t zEnd, std::size_t zSize, std::uintptr_t aEnd, std::size_t aSize,
		const signed char* zs, const std::uint16_t* xlat, const std::uint16_t* aLUT, std::uint16_t tint = 0)
	{
		const DepthRow z{ zMin, { zb, zEnd, zSize }, zs };
		const AlphaRow alpha{ { ab, aEnd, aSize }, aLUT, tint };

		Draw16<Encoding::RLE, Color::Alpha, Depth::Read>(dst, src, length, leadskip, xlat, 0, z, alpha);
	}

	inline void FastRLEBlitTransXlatAlphaZReadWrite16(std::uint16_t* dst, const unsigned char* src, int length,
		int leadskip, int zMin, std::uint16_t* zb, std::uint16_t* ab,
		std::uintptr_t zEnd, std::size_t zSize, std::uintptr_t aEnd, std::size_t aSize,
		const signed char* zs, const std::uint16_t* xlat, const std::uint16_t* aLUT, std::uint16_t tint = 0)
	{
		const DepthRow z{ zMin, { zb, zEnd, zSize }, zs };
		const AlphaRow alpha{ { ab, aEnd, aSize }, aLUT, tint };

		Draw16<Encoding::RLE, Color::Alpha, Depth::Write>(dst, src, length, leadskip, xlat, 0, z, alpha);
	}

	inline void FastRLEBlitTransLucentAlphaZRead16(std::uint16_t* dst, const unsigned char* src, int length,
		int leadskip, int zMin, std::uint16_t* zb, std::uint16_t* ab,
		std::uintptr_t zEnd, std::size_t zSize, std::uintptr_t aEnd, std::size_t aSize,
		const signed char* zs, const std::uint16_t* xlat, const std::uint16_t* aLUT, std::uint16_t mask, int pct)
	{
		Draw16<Encoding::RLE, Color::Alpha, Depth::Read>(
			dst, src, length, leadskip, xlat, mask,
			{ zMin, { zb, zEnd, zSize }, zs }, { { ab, aEnd, aSize }, aLUT }, pct);
	}

	inline void FastRLEBlitTransLucentAlphaZRead16Fixed(std::uint16_t* dst, const unsigned char* src, int length,
		int leadskip, int zMin, std::uint16_t* zb, std::uint16_t* ab,
		std::uintptr_t zEnd, std::size_t zSize, std::uintptr_t aEnd, std::size_t aSize,
		const signed char* zs, const std::uint16_t* xlat, const std::uint16_t* aLUT, int pct)
	{
		const DepthRow z{ zMin, { zb, zEnd, zSize }, zs };
		const AlphaRow alpha{ { ab, aEnd, aSize }, aLUT };

		Draw16<Encoding::RLE, Color::FixedAlpha, Depth::Read>(
			dst, src, length, leadskip, xlat, 0, z, alpha, pct);
	}

	enum class BlitOp : std::uint8_t
	{
		BitPlainXlat, BitTransXlat, BitTransDarken, BitTransXlatZRead, BitTransDarkenZRead,
		BitTransXlatAlphaZRead, BitTransXlatAlphaZReadWrite, BitTransLucent75AlphaZRead,
		BitTransLucent50AlphaZRead, BitTransLucent25AlphaZRead,
		RleTransXlat, RleTransDarken, RleTransLucent75, RleTransLucent50, RleTransLucent25,
		RleTransXlatZRead, RleTransDarkenZRead, RleTransLucent75ZRead, RleTransLucent50ZRead,
		RleTransLucent25ZRead, RleTransXlatAlpha, RleTransLucent75Alpha, RleTransLucent50Alpha,
		RleTransLucent25Alpha, RleTransXlatAlphaZRead, RleTransXlatAlphaZReadWrite,
		RleTransLucent75AlphaZRead, RleTransLucent50AlphaZRead, RleTransLucent25AlphaZRead
	};

	struct BlitCmd
	{
		BlitOp op{};
		int y0 = 0, height = 0, width = 0, leadskip = 0;
		unsigned char* dbuffer = nullptr;
		int dstride = 0;
		const unsigned char* sbuffer = nullptr;
		int sstride = 0;
		const std::uint16_t* xlat = nullptr, *aLUT = nullptr;
		std::uint16_t mask = 0, tint = 0;
		bool use_z = false, use_alpha = false, shaped = false;
		std::uint16_t* zb = nullptr, *ab = nullptr;
		std::uintptr_t z_end = 0, a_end = 0;
		std::size_t z_size = 0, a_size = 0;
		int z_pitch = 0, a_pitch = 0;
		const signed char* zs = nullptr;
		int z_shapew = 0;
		int current_z = 0, z_frac = 0, z_den = 0, z_num = 0, z_inc = 0;
	};

	inline bool LoadBlitDepth(BlitCmd& cmd, REGISTERS* r, bool rle)
	{
		const Address zinst = Read<Address>(0x00887644);

		if (!zinst)
			return false;

		const Address stack = r->ESP();
		cmd.zb = Read<std::uint16_t*>(stack, rle ? 0x14 : 0x18);
		cmd.z_end = Read<Address>(zinst, 0x1C);
		cmd.z_size = Read<std::size_t>(zinst, 0x20);

		if (!cmd.zb || !cmd.z_end || !cmd.z_size)
			return false;

		cmd.z_pitch = Read<int>(stack, rle ? 0x2C : 0x20);
		cmd.current_z = static_cast<int>(rle ? r->ESI() : r->EBP());

		if (rle)
		{
			cmd.zs = Read<const signed char*>(stack, 0x10);

			if (!cmd.zs)
				return false;

			cmd.shaped = Read<Address>(stack, 0xA4) != 0;

			if (cmd.shaped)
			{
				cmd.z_shapew = Read<int>(stack, 0x30);
				return true;
			}
		}

		const Address grad = Read<Address>(stack, rle ? 0x38 : 0x78);

		if (!grad)
			return false;

		cmd.z_frac = Read<int>(stack, rle ? 0x8C : 0x1C);
		cmd.z_den = Read<int>(stack, rle ? 0x20 : 0x28);
		cmd.z_num = Read<int>(stack, rle ? 0x24 : 0x2C);
		cmd.z_inc = Read<int>(grad, 0x10);
		return true;
	}

	inline bool LoadBlitAlpha(BlitCmd& cmd, Address stack, Address blitter, bool rle)
	{
		const Address ainst = Read<Address>(0x0087E8A4);
		const std::uint16_t* abase = Read<const std::uint16_t*>(blitter, 8);
		cmd.ab = Read<std::uint16_t*>(stack, rle ? 0x18 : 0x10);

		if (!ainst || !abase || !cmd.ab)
			return false;

		cmd.a_end = Read<Address>(ainst, 0x1C);
		cmd.a_size = Read<std::size_t>(ainst, 0x20);

		if (!cmd.a_end || !cmd.a_size)
			return false;

		cmd.a_pitch = Read<int>(stack, rle ? 0x34 : 0x24);
		cmd.aLUT = RetailAlphaRow(abase, Read<int>(stack, rle ? 0x9C : 0x7C));
		return true;
	}

	inline std::uint16_t* NextBlitRow(std::uint16_t* ptr, int pitch, std::uintptr_t end, std::size_t size)
	{
		const auto next = reinterpret_cast<std::uintptr_t>(ptr) + static_cast<std::size_t>(pitch) * sizeof(*ptr);
		return WrapBlit16(reinterpret_cast<std::uint16_t*>(next), end, size);
	}

	inline void AdvanceBlitCmd(BlitCmd& c)
	{
		c.dbuffer += c.dstride;

		if (c.op >= BlitOp::RleTransXlat)
		{
			std::uint16_t bytes;
			std::memcpy(&bytes, c.sbuffer, sizeof(bytes));
			c.sbuffer += bytes;
		}
		else
		{
			c.sbuffer += c.sstride;
		}

		if (c.use_z)
		{
			c.zb = NextBlitRow(c.zb, c.z_pitch, c.z_end, c.z_size);

			if (c.shaped)
			{
				c.zs += c.z_shapew;
			}
			else
			{
				c.z_frac += c.z_den;

				if (c.z_frac >= c.z_num)
				{
					c.current_z += c.z_inc;
					c.z_frac -= c.z_num;
				}
			}
		}

		if (c.use_alpha)
			c.ab = NextBlitRow(c.ab, c.a_pitch, c.a_end, c.a_size);
	}

	inline void ExecuteBlitCmd(const BlitCmd& cmd)
	{
		BlitCmd c = cmd;
		const int n = c.width, skip = c.leadskip;
		const std::uint16_t* xlat = c.xlat;

		auto rows = [&](auto draw)
		{
			const int header = c.op >= BlitOp::RleTransXlat ? 2 : 0;

			for (int y = 0;;)
			{
				draw(reinterpret_cast<std::uint16_t*>(c.dbuffer), c.sbuffer + header);

				if (++y == c.height)
					break;

				AdvanceBlitCmd(c);
			}
		};

		auto bitLucent = [&](int pct)
		{
			rows([&](auto* d, auto* s)
			{
				FastBlitTransLucentAlphaZRead16(d, s, n, c.current_z, c.zb, c.ab, c.z_end, c.z_size,
					c.a_end, c.a_size, xlat, c.aLUT, c.mask, pct);
			});
		};

		auto rleLucent = [&]<bool Z, bool Alpha>(int pct)
		{
			rows([&](auto* d, auto* s)
			{
				if constexpr (Z && Alpha)
				{
					FastRLEBlitTransLucentAlphaZRead16(d, s, n, skip, c.current_z, c.zb, c.ab,
						c.z_end, c.z_size, c.a_end, c.a_size, c.zs, xlat, c.aLUT, c.mask, pct);
				}
				else if constexpr (Z)
				{
					FastRLEBlitTransLucentZRead16(d, s, n, skip, c.current_z, c.zb, c.z_end,
						c.z_size, c.zs, xlat, c.mask, pct);
				}
				else if constexpr (Alpha)
				{
					FastRLEBlitTransLucentAlpha16(d, s, n, skip, c.ab, c.a_end, c.a_size, xlat, c.aLUT, c.mask, pct);
				}
				else
				{
					FastRLEBlitTransLucent16(d, s, n, skip, xlat, c.mask, pct);
				}
			});
		};

		auto rleLucentFixed = [&](int pct)
		{
			rows([&](auto* d, auto* s)
			{
				FastRLEBlitTransLucentAlphaZRead16Fixed(d, s, n, skip, c.current_z, c.zb, c.ab,
					c.z_end, c.z_size, c.a_end, c.a_size, c.zs, xlat, c.aLUT, pct);
			});
		};

		switch (c.op)
		{
		case BlitOp::BitPlainXlat:
			return rows([&](auto* d, auto* s) { FastBlitPlainXlat16(d, s, n, xlat); });
		case BlitOp::BitTransXlat:
			return rows([&](auto* d, auto* s) { FastBlitTransXlat16(d, s, n, xlat); });
		case BlitOp::BitTransDarken:
			return rows([&](auto* d, auto* s) { FastBlitTransDarken16(d, s, n, c.mask); });
		case BlitOp::BitTransXlatZRead:
			return rows([&](auto* d, auto* s)
			{
				FastBlitTransXlatZRead16(d, s, n, c.current_z, c.zb, c.z_end, c.z_size, xlat);
			});
		case BlitOp::BitTransDarkenZRead:
			return rows([&](auto* d, auto* s)
			{
				FastBlitTransDarkenZRead16(d, s, n, c.current_z, c.zb, c.z_end, c.z_size, c.mask);
			});
		case BlitOp::BitTransXlatAlphaZRead:
			return rows([&](auto* d, auto* s)
			{
				FastBlitTransXlatAlphaZRead16(d, s, n, c.current_z, c.zb, c.ab, c.z_end, c.z_size,
					c.a_end, c.a_size, xlat, c.aLUT, c.tint);
			});
		case BlitOp::BitTransXlatAlphaZReadWrite:
			return rows([&](auto* d, auto* s)
			{
				FastBlitTransXlatAlphaZReadWrite16(d, s, n, c.current_z, c.zb, c.ab, c.z_end, c.z_size,
					c.a_end, c.a_size, xlat, c.aLUT);
			});
		case BlitOp::BitTransLucent75AlphaZRead: return bitLucent(75);
		case BlitOp::BitTransLucent50AlphaZRead: return bitLucent(50);
		case BlitOp::BitTransLucent25AlphaZRead: return bitLucent(25);
		case BlitOp::RleTransXlat:
			return rows([&](auto* d, auto* s) { FastRLEBlitTransXlat16(d, s, n, skip, xlat); });
		case BlitOp::RleTransDarken:
			return rows([&](auto* d, auto* s) { FastRLEBlitTransDarken16(d, s, n, skip, c.mask); });
		case BlitOp::RleTransLucent75: return rleLucent.template operator()<false, false>(75);
		case BlitOp::RleTransLucent50: return rleLucent.template operator()<false, false>(50);
		case BlitOp::RleTransLucent25: return rleLucent.template operator()<false, false>(25);
		case BlitOp::RleTransXlatZRead:
			return rows([&](auto* d, auto* s)
			{
				FastRLEBlitTransXlatZRead16(d, s, n, skip, c.current_z, c.zb, c.z_end, c.z_size, c.zs, xlat);
			});
		case BlitOp::RleTransDarkenZRead:
			return rows([&](auto* d, auto* s)
			{
				FastRLEBlitTransDarkenZRead16(d, s, n, skip, c.current_z, c.zb, c.z_end, c.z_size, c.zs, c.mask);
			});
		case BlitOp::RleTransLucent75ZRead: return rleLucent.template operator()<true, false>(75);
		case BlitOp::RleTransLucent50ZRead: return rleLucent.template operator()<true, false>(50);
		case BlitOp::RleTransLucent25ZRead: return rleLucent.template operator()<true, false>(25);
		case BlitOp::RleTransXlatAlpha:
			return rows([&](auto* d, auto* s)
			{
				FastRLEBlitTransXlatAlpha16(d, s, n, skip, c.ab, c.a_end, c.a_size, xlat, c.aLUT);
			});
		case BlitOp::RleTransLucent75Alpha: return rleLucent.template operator()<false, true>(75);
		case BlitOp::RleTransLucent50Alpha: return rleLucent.template operator()<false, true>(50);
		case BlitOp::RleTransLucent25Alpha: return rleLucent.template operator()<false, true>(25);
		case BlitOp::RleTransXlatAlphaZRead:
			return rows([&](auto* d, auto* s)
			{
				FastRLEBlitTransXlatAlphaZRead16(d, s, n, skip, c.current_z, c.zb, c.ab, c.z_end, c.z_size,
					c.a_end, c.a_size, c.zs, xlat, c.aLUT, c.tint);
			});
		case BlitOp::RleTransXlatAlphaZReadWrite:
			return rows([&](auto* d, auto* s)
			{
				FastRLEBlitTransXlatAlphaZReadWrite16(d, s, n, skip, c.current_z, c.zb, c.ab, c.z_end, c.z_size,
					c.a_end, c.a_size, c.zs, xlat, c.aLUT, c.tint);
			});
		case BlitOp::RleTransLucent75AlphaZRead:
			return Phobos::Config::FixTransparencyBlitters ? rleLucentFixed(75) : rleLucent.template operator()<true, true>(75);
		case BlitOp::RleTransLucent50AlphaZRead:
			return Phobos::Config::FixTransparencyBlitters ? rleLucentFixed(50) : rleLucent.template operator()<true, true>(50);
		case BlitOp::RleTransLucent25AlphaZRead:
			return Phobos::Config::FixTransparencyBlitters ? rleLucentFixed(25) : rleLucent.template operator()<true, true>(25);
		}
	}

	// Verify that the decoded row range is inside the target 16bpp surface before
	// taking the fast 8-pixel path. If the blit frame does not match the surface
	// (for example a UI/dialog blit with stale or unexpected parameters), fall
	// back to the original blitter instead of writing past the surface.
	inline bool ValidateBlitTarget(Address surface, const BlitCmd& cmd)
	{
		if (!surface || !cmd.dbuffer || cmd.width <= 0 || cmd.height <= 0 || cmd.dstride <= 0)
			return false;

		CpuSurfaceView view;

		if (!GetCpuSurfaceView(surface, view) || view.bpp != 2 || cmd.dstride != view.pitch)
			return false;

		const auto base = reinterpret_cast<std::uintptr_t>(view.base);
		const auto dst = reinterpret_cast<std::uintptr_t>(cmd.dbuffer);
		const auto pitch = static_cast<std::uintptr_t>(cmd.dstride);
		const std::uint64_t total = static_cast<std::uint64_t>(pitch) * static_cast<std::uint64_t>(view.height);

		if (dst < base || dst - base >= total)
			return false;

		const std::uintptr_t offset = dst - base;
		const std::uintptr_t xOffset = offset % pitch;
		const int row = static_cast<int>(offset / pitch);

		if (row < 0 || row + cmd.height > view.height)
			return false;

		if (xOffset + static_cast<std::uintptr_t>(cmd.width) * 2u > pitch)
			return false;

		return true;
	}

	enum BlitFlags : unsigned
	{
		BlitZ = 1, BlitAlpha = 2, BlitDarken = 4, BlitLucent = 8, BlitTint = 16
	};

	template <bool Rle>
	struct BlitRows16
	{
		REGISTERS* regs;
		Address blitter;
		int height;
		unsigned char* dbuffer;

		unsigned Run(BlitOp op, unsigned flags = 0) const
		{
			constexpr unsigned done = Rle ? 0x00437EE0u : 0x0043797Au;
			const Address stack = regs->ESP();
			BlitCmd cmd;
			cmd.op = op;
			cmd.height = height;
			cmd.width = Read<int>(stack, Rle ? 0x74 : 0x54);
			cmd.dbuffer = dbuffer;
			cmd.sbuffer = Rle
				? reinterpret_cast<const unsigned char*>(regs->EDI())
				: Read<const unsigned char*>(stack, 0x60);

			if (cmd.width <= 0 || !cmd.dbuffer || !cmd.sbuffer)
				return 0;

			cmd.dstride = Read<int>(stack, Rle ? 0x94 : 0x68);

			// Destination surface is saved at stack+0x1C for RLE_Blit and
			// stack+0x30 for Bit_Blit.
			const Address targetSurface = Read<Address>(stack, Rle ? 0x1C : 0x30);

			if (!ValidateBlitTarget(targetSurface, cmd))
				return 0;

			if constexpr (Rle)
				cmd.leadskip = Read<int>(stack, 0x98);
			else
				cmd.sstride = Read<int>(stack, 0x74);

			cmd.use_z = (flags & BlitZ) != 0;
			cmd.use_alpha = (flags & BlitAlpha) != 0;

			if (flags & BlitDarken)
			{
				cmd.mask = Read<std::uint16_t>(blitter, 4);
			}
			else
			{
				cmd.xlat = Read<const std::uint16_t*>(blitter, 4);

				if (!cmd.xlat)
					return 0;

				if (flags & BlitLucent)
					cmd.mask = Read<std::uint16_t>(blitter, cmd.use_alpha ? 0x0C : 8);

				if (flags & BlitTint)
					cmd.tint = Read<std::uint16_t>(stack, Rle ? 0xB0 : 0x80);
			}

			if (cmd.use_z && !LoadBlitDepth(cmd, regs, Rle))
				return 0;

			if (cmd.use_alpha && !LoadBlitAlpha(cmd, stack, blitter, Rle))
				return 0;

			if constexpr (Rle)
			{
				if ((flags & BlitLucent)
					&& FxDedup.Contains(cmd.dbuffer, cmd.dstride, height)
					&& FxDedup.ShouldSkip(
						reinterpret_cast<std::uintptr_t>(cmd.sbuffer),
						reinterpret_cast<std::uintptr_t>(cmd.xlat),
						reinterpret_cast<std::uintptr_t>(cmd.dbuffer)))
				{
					return done;
				}
			}

			ExecuteBlitCmd(cmd);
			return done;
		}
	};

	// Table-driven fast 16bpp bit blitter with an 8-pixel SIMD path and scalar fallback.
	DEFINE_HOOK(0x437878, Surface_BitBlitFast, 0x7)
	{
		if (!R->ESP())
			return 0;

		unsigned char* dbuffer = Read<unsigned char*>(R->ESP(), 0x14);
		const int height = static_cast<int>(R->ESI());

		if (height <= 0)
			return 0x0043797Au;

		const Address blitter = Read<Address>(R->ESP(), 0x70);

		if (!blitter || !Read<Address>(blitter))
			return 0;

		const BlitRows16<false> rows{ R, blitter, height, dbuffer };

		switch (Method<Address>(blitter, 4))
		{
		case 0x4912B0u: return rows.Run(BlitOp::BitTransXlat);
		case 0x4924C0u: return rows.Run(BlitOp::BitPlainXlat);
		case 0x492670u: return rows.Run(BlitOp::BitTransDarken, BlitDarken);
		case 0x492B00u: return rows.Run(BlitOp::BitTransXlatZRead, BlitZ);
		case 0x492D20u: return rows.Run(BlitOp::BitTransDarkenZRead, BlitZ | BlitDarken);
		case 0x494B60u: return rows.Run(BlitOp::BitTransXlatAlphaZRead, BlitZ | BlitAlpha | BlitTint);
		case 0x4958D0u: return rows.Run(BlitOp::BitTransXlatAlphaZReadWrite, BlitZ | BlitAlpha);
		case 0x494F20u: return rows.Run(BlitOp::BitTransLucent75AlphaZRead, BlitZ | BlitAlpha | BlitLucent);
		case 0x4950C0u: return rows.Run(BlitOp::BitTransLucent50AlphaZRead, BlitZ | BlitAlpha | BlitLucent);
		case 0x495250u: return rows.Run(BlitOp::BitTransLucent25AlphaZRead, BlitZ | BlitAlpha | BlitLucent);
		default: return 0;
		}
	}

	// Table-driven fast 16bpp RLE blitter with an 8-pixel SIMD path and scalar fallback.
	DEFINE_HOOK(0x437D8F, Surface_RleBlitFast, 0x7)
	{
		if (!R->ESP())
			return 0;

		unsigned char* dbuffer = Read<unsigned char*>(R->ESP(), 0x88);
		const int height = static_cast<int>(R->EAX());

		if (height <= 0)
			return 0x00437EE0u;

		const Address blitter = Read<Address>(R->ESP(), 0x90);

		if (!blitter || !Read<Address>(blitter))
			return 0;

		const BlitRows16<true> rows{ R, blitter, height, dbuffer };

		switch (Method<Address>(blitter, 4))
		{
		case 0x4960A0u: return rows.Run(BlitOp::RleTransXlat);
		case 0x496250u: return rows.Run(BlitOp::RleTransDarken, BlitDarken);
		case 0x496310u: return rows.Run(BlitOp::RleTransLucent75, BlitLucent);
		case 0x4963F0u: return rows.Run(BlitOp::RleTransLucent50, BlitLucent);
		case 0x4964D0u: return rows.Run(BlitOp::RleTransLucent25, BlitLucent);
		case 0x4965B0u: return rows.Run(BlitOp::RleTransXlatZRead, BlitZ);
		case 0x496820u: return rows.Run(BlitOp::RleTransDarkenZRead, BlitZ | BlitDarken);
		case 0x496930u: return rows.Run(BlitOp::RleTransLucent75ZRead, BlitZ | BlitLucent);
		case 0x496A80u: return rows.Run(BlitOp::RleTransLucent50ZRead, BlitZ | BlitLucent);
		case 0x496BC0u: return rows.Run(BlitOp::RleTransLucent25ZRead, BlitZ | BlitLucent);
		case 0x4978C0u: return rows.Run(BlitOp::RleTransXlatAlpha, BlitAlpha);
		case 0x497B80u: return rows.Run(BlitOp::RleTransLucent75Alpha, BlitAlpha | BlitLucent);
		case 0x497CF0u: return rows.Run(BlitOp::RleTransLucent50Alpha, BlitAlpha | BlitLucent);
		case 0x497E60u: return rows.Run(BlitOp::RleTransLucent25Alpha, BlitAlpha | BlitLucent);
		case 0x497FD0u: return rows.Run(BlitOp::RleTransXlatAlphaZRead, BlitZ | BlitAlpha | BlitTint);
		case 0x4990E0u: return rows.Run(BlitOp::RleTransXlatAlphaZReadWrite, BlitZ | BlitAlpha);
		case 0x4984D0u: return rows.Run(BlitOp::RleTransLucent75AlphaZRead, BlitZ | BlitAlpha | BlitLucent);
		case 0x4986D0u: return rows.Run(BlitOp::RleTransLucent50AlphaZRead, BlitZ | BlitAlpha | BlitLucent);
		case 0x4988C0u: return rows.Run(BlitOp::RleTransLucent25AlphaZRead, BlitZ | BlitAlpha | BlitLucent);
		default: return 0;
		}
	}

#pragma endregion

#pragma region Pathfinding

	// YRpp now defines FacingType as an int-sized enum; path direction buffers are
	// read and written as raw 32-bit values below.
	static_assert(sizeof(FacingType) == sizeof(int));

	inline float RetailFastSqrtFromTable(std::uint32_t d2, const std::uint32_t* tab)
	{
		if (d2 == 0) return 0.0f;
		float f = static_cast<float>(static_cast<double>(d2));
		std::uint32_t bits;
		std::memcpy(&bits, &f, sizeof(bits));
		std::int16_t expo = static_cast<std::int16_t>((bits >> 23) - 127);
		bits &= 0x007FFFFFu;
		if (expo & 1) bits |= 0x00800000u;
		expo >>= 1;
		std::uint32_t const out = tab[bits >> 10] + (static_cast<std::uint32_t>(static_cast<int>(expo) + 127) << 23);
		std::memcpy(&f, &out, sizeof(f));
		return f;
	}

	class RetailFastSqrtLut
	{
		float* SmallTable = nullptr;

	public:
		float Lookup(int d2, const std::uint32_t* tab)
		{
			if (static_cast<unsigned>(d2) < 4096u)
			{
				if (!SmallTable)
				{
					SmallTable = static_cast<float*>(std::malloc(4096u * sizeof(float)));

					if (SmallTable)
					{
						for (std::uint32_t i = 0; i < 4096u; ++i)
							SmallTable[i] = RetailFastSqrtFromTable(i, tab);
					}
				}

				if (SmallTable)
					return SmallTable[d2];
			}

			return RetailFastSqrtFromTable(static_cast<std::uint32_t>(d2), tab);
		}
	};

	static constexpr int PathNodeLimit = 131072;

	struct RegularPathNode
	{
		static constexpr std::uint32_t ParentMask = (std::uint32_t(1) << 18) - 1u;

		std::uint32_t CellSlot = 0;
		std::uint32_t Link = 0;
		int PathLength = 0;
		float MoveCost = 0.0f;
		float score = 0.0f;

		static bool ValidLink(int parent, int height, unsigned face)
		{
			return parent >= -1 && parent < PathNodeLimit
				&& height >= -512 && height <= 511 && face <= 8;
		}

		static std::uint32_t PackLink(int parent, int height, unsigned face)
		{
			return (parent < 0 ? 0u : static_cast<std::uint32_t>(parent + 1))
				| (static_cast<std::uint32_t>(face) << 18)
				| (static_cast<std::uint32_t>(height + 512) << 22);
		}

		int parent() const
		{
			const auto encoded = Link & ParentMask;
			return encoded ? static_cast<int>(encoded) - 1 : -1;
		}

		int CellHeight() const
		{
			return static_cast<int>((Link >> 22) & 0x3FFu) - 512;
		}

		unsigned StepFace() const
		{
			return (Link >> 18) & 0xFu;
		}
	};

	static_assert(sizeof(RegularPathNode) == 20);

	class RegularMinHeap
	{
	public:
		static constexpr int MaxNodes = PathNodeLimit;
		struct Item
		{
			float score;
			std::uint32_t NodeIndex;
		};

		~RegularMinHeap()
		{
			Release();
		}

		void Release()
		{
			if (Items)
			{
				std::free(Items);
				Items = nullptr;
			}

			ItemCount = 0;
		}

		void Clear()
		{
			if (!Items)
			{
				Items = static_cast<Item*>(std::malloc((MaxNodes + 1) * sizeof(Item)));

				if (!Items)
				{
					ItemCount = 0;
					return;
				}
			}

			ItemCount = 0;
		}
		bool Empty() const
		{
			return ItemCount == 0;
		}
		int Size() const
		{
			return ItemCount;
		}

		void Push(float score, std::uint32_t idx)
		{
			if (ItemCount >= MaxNodes) return;
			if (!Items) Clear();
			if (!Items) return;
			int pos = ++ItemCount;
			while (pos > 1 && score < Items[pos / 2].score)
			{
				Items[pos] = Items[pos / 2];
				pos /= 2;
			}
			Items[pos] = {score, idx};
		}

		int Pop()
		{
			if (Empty()) return -1;
			int const result = static_cast<int>(Items[1].NodeIndex);
			auto const tail = Items[ItemCount--];
			if (!Empty()) SiftDown(tail);
			return result;
		}

		int ReplaceOrPop(int candidateIndex, float candidateScore)
		{
			if (candidateIndex < 0) return Pop();
			if (Empty() || candidateScore < Items[1].score) return candidateIndex;
			int const result = static_cast<int>(Items[1].NodeIndex);
			SiftDown({candidateScore, static_cast<std::uint32_t>(candidateIndex)});
			return result;
		}

	private:
		Item* Items = nullptr;
		int ItemCount = 0;

		void SiftDown(Item item)
		{
			int pos = 1;
			while (pos * 2 <= ItemCount)
			{
				int child = pos * 2;
				if (child < ItemCount && !(Items[child].score <= Items[child + 1].score)) ++child;
				if (!(Items[child].score < item.score)) break;
				Items[pos] = Items[child];
				pos = child;
			}
			Items[pos] = item;
		}
	};

	class RegularPathScratch
	{
		RegularPathNode* Nodes = nullptr;
		int ActiveNodes = 0;
		SearchTable<std::int16_t> FlatBlocked;

	public:
		RegularMinHeap MinHeap;

		~RegularPathScratch()
		{
			Release();
		}

		void Release()
		{
			if (Nodes)
			{
				std::free(Nodes);
				Nodes = nullptr;
			}

			ActiveNodes = 0;
			MinHeap.Release();
			FlatBlocked.Release();
		}

		bool Reset(int gridCells)
		{
			if (gridCells < 0) return false;

			if (!Nodes)
			{
				Nodes = static_cast<RegularPathNode*>(std::malloc(RegularMinHeap::MaxNodes * sizeof(RegularPathNode)));

				if (!Nodes)
					return false;
			}

			MinHeap.Clear();

			if (!FlatBlocked.Reset(static_cast<std::size_t>(gridCells)))
				return false;

			ActiveNodes = 0;
			return true;
		}

		int AllocNode(std::uint32_t CellSlot, int parent, int CellHeight, int PathLength,
					  float MoveCost, float score, std::uint8_t StepFace)
		{
			if (ActiveNodes >= RegularMinHeap::MaxNodes
				|| !RegularPathNode::ValidLink(parent, CellHeight, StepFace))
			{
				return -1;
			}

			RegularPathNode node;
			node.CellSlot = CellSlot;
			node.Link = RegularPathNode::PackLink(parent, CellHeight, StepFace);
			node.PathLength = PathLength;
			node.MoveCost = MoveCost;
			node.score = score;
			Nodes[ActiveNodes] = node;
			return ActiveNodes++;
		}

		RegularPathNode& Node(int idx)
		{
			return Nodes[idx];
		}
		const RegularPathNode& Node(int idx) const
		{
			return Nodes[idx];
		}
		RegularMinHeap& Heap()
		{
			return MinHeap;
		}

		bool IsFlatBlocked(int idx, int height) const
		{
			if (idx < 0 || height < INT16_MIN || height > INT16_MAX)
				return false;

			const auto* stored = FlatBlocked.Find(static_cast<std::size_t>(idx));
			return stored && *stored == static_cast<std::int16_t>(height);
		}

		void MarkFlatBlocked(int idx, int height)
		{
			if (idx < 0 || height < INT16_MIN || height > INT16_MAX)
				return;

			FlatBlocked.Set(static_cast<std::size_t>(idx), static_cast<std::int16_t>(height));
		}
	};

	static constexpr short AdjacentCellDx[8] = {0, 1, 1, 1, 0, -1, -1, -1};
	static constexpr short AdjacentCellDy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};

	struct AvoidanceGuard
	{
		Address astar;
		Address foot;

		AvoidanceGuard(Address search, Address unit, int avoidance)
			: astar(search), foot(avoidance ? unit : 0)
		{
			Toggle();
		}

		~AvoidanceGuard()
		{
			Toggle();
		}

		void Toggle() const
		{
			// Apply_Path_Collision_Avoidance can switch Avoidance to NONE when
			// there is no path to mark. The original code re-checks the field
			// before the ending call; mirror that so we never toggle stray
			// IsPredictedPath flags on a second call.
			if (foot && Read<int>(astar, 0x3C) != 0)
				reinterpret_cast<void(__thiscall*)(Address, Address)>(0x0042ACF0)(astar, foot);
		}
	};

	static RegularPathScratch RegularScratch;

	// Serial fast A* path search with lazy scratch buffers; node capacities match
	// the AStarFix limits. Any unsupported configuration falls back to retail A*.
	DEFINE_HOOK(0x429A90, AStarClass_FindPathRegular_Fast, 0x7)
	{
		const Address astar = R->ECX();
		if (!astar || !R->ESP()) return 0;
		const Address fromPtr = Read<Address>(R->ESP(), 4);
		const Address toPtr = Read<Address>(R->ESP(), 8);
		const Address foot = Read<Address>(R->ESP(), 12);
		auto* const moves = Read<int*>(R->ESP(), 16);
		int maxLoops = Read<int>(R->ESP(), 20);
		bool const withHS = Read<unsigned char>(R->ESP(), 24) != 0;
		if (!fromPtr || !toPtr || !foot || !moves) return 0;

		auto const* mapArray = Read<const Address*>(0x0087F924);
		int const stride = Read<int>(0x0089C2DC);
		Address const cellSubzones = Read<Address>(0x0087F858);
		int const cellZoneCount = Read<int>(0x0087F854);
		int const playWidth = Read<int>(0x0087F8DC);
		int const playHeight = Read<int>(0x0087F8E0);
		if (!mapArray || Read<int>(0x0087F928) < 0x40000 || stride <= 0 || stride > 1024 || !cellSubzones || cellZoneCount <= 0 || unsigned(cellZoneCount) > (UINTPTR_MAX - cellSubzones) / 10u || playWidth <= 0 || playWidth > 512 || playHeight <= 0 || playHeight > 512) return 0;

		auto const inMap = [](CellWord w)
		{
			return static_cast<unsigned>(w.x) < 512u && static_cast<unsigned>(w.y) < 512u;
		};
		auto const fromCoords = Read<CellWord>(fromPtr);
		auto const toCoords = Read<CellWord>(toPtr);
		if (!inMap(fromCoords) || !inMap(toCoords)) return 0;
		auto const* fromSlot = &mapArray[(fromCoords.y << 9) + fromCoords.x];
		auto const* toSlot = &mapArray[(toCoords.y << 9) + toCoords.x];
		Address const fromCell = *fromSlot, toCell = *toSlot;
		auto const noPath = [&]
		{
			R->EAX(0);
			return 0x0042A43Bu;
		};
		if (!fromCell || !toCell) return noPath();
		if (fromCoords.x >= stride || fromCoords.y >= stride || toCoords.x >= stride || toCoords.y >= stride) return 0;

		if (!Read<Address>(foot)) return 0;
		auto const queryRtti = Method<QueryInt>(foot, 0x2C);
		auto const queryType = Method<QueryType>(foot, 0x84);
		if (!queryRtti || !queryType) return 0;
		int const rtti = queryRtti(foot);
		Address const ttype = queryType(foot);
		if (!ttype || Read<unsigned char>(ttype, 0xC94) != 0) return 0;

		int const destHeight = int(Read<signed char>(toCell, 0x11B)) + ((rtti == 2 || !(Read<std::uint32_t>(toCell, 0x140) & 0x100u)) ? 0 : 4);
		int const startHeight = int(Read<signed char>(fromCell, 0x11B));
		int curHeight = startHeight + ((rtti == 2 || !Read<unsigned char>(foot, 0x8C)) ? 0 : 4);
		Write<int>(astar, destHeight, 0x34);
		Write<int>(astar, curHeight, 0x30);
		Write<int>(astar, Read<int>(ttype, 0x67C), 0x2C);
		Write<int>(astar, 0, 0x6C);
		Write<CellWord>(astar, fromCoords, 0x70);
		if (fromCoords.x == toCoords.x && fromCoords.y == toCoords.y && curHeight == destHeight) return noPath();

		auto* const regVis = Read<int*>(astar, 0x18);
		auto* const brVis = Read<int*>(astar, 0x1C);
		auto* const brCost = Read<float*>(astar, 0x20);
		auto* const regCost = Read<float*>(astar, 0x24);
		int const uniqueId = Read<int>(astar, 0x28);
		auto const* fineFinalIds = Read<const int*>(astar, 0x40);
		int const fineCount = withHS ? Read<int>(0x0087F85C) : 0;
		int const avoidance = Read<int>(astar, 0x3C);
		float const moveMul = Read<float>(astar, 0x04);
		bool const useLoco = Read<unsigned char>(astar, 0x08) != 0;
		if (!regVis || !brVis || !brCost || !regCost || (withHS && (!fineFinalIds || fineCount <= 0))) return 0;
		int const gridCells = stride * stride;
		if (gridCells <= 0 || gridCells > 1048576) return 0;

		using CanEnterCellFn = int(__thiscall*)(Address, Address, int, int, Address, bool);
		using GetMoveCostFn = double(__thiscall*)(Address, Address, Address, bool, int, Address);
		auto const canEnterFn = Method<CanEnterCellFn>(foot, 0x1AC);
		auto const getCostFn = reinterpret_cast<GetMoveCostFn>(0x00429830);
		if (!canEnterFn) return 0;

		AvoidanceGuard guard(astar, foot, avoidance);
		if (!RegularScratch.Reset(gridCells)) return 0;
		static RetailFastSqrtLut RegularSqrtLut;
		auto const* sqrtTable = reinterpret_cast<const std::uint32_t*>(0x008650BCu);
		int const dx0 = fromCoords.x - toCoords.x, dy0 = fromCoords.y - toCoords.y;
		if (RegularScratch.AllocNode(reinterpret_cast<Address>(fromSlot), -1, curHeight, 1, 0.0f,
									 RegularSqrtLut.Lookup(dx0 * dx0 + dy0 * dy0, sqrtTable), 0) < 0) return 0;
		int const startIndex = fromCoords.x + stride * fromCoords.y;
		if (curHeight > startHeight)
		{
			brVis[startIndex] = uniqueId;
			brCost[startIndex] = 0.0f;
		}
		else
		{
			regVis[startIndex] = uniqueId;
			regCost[startIndex] = 0.0f;
		}

		Address const unitType = rtti == 1 ? Read<Address>(foot, 0x6C4) : 0;
		bool const isPassive = unitType && Read<unsigned char>(unitType, 0xE0C) != 0;
		if (maxLoops < 0) maxLoops = 0xFFF7;
		int facingOffsets[8] = {};
		std::memcpy(facingOffsets, reinterpret_cast<const void*>(static_cast<Address>(0x0089A304)), sizeof(facingOffsets));
		int const zoneStride = playWidth + playHeight + 1;
		auto const* tubes = Read<const Address*>(0x008B413C);
		auto const* hierPath0 = reinterpret_cast<const std::uint16_t*>(astar + 0xBCu);
		static constexpr int offsets[8] = {-512, -511, 1, 513, 512, 511, -1, -513};
		static constexpr float facingCosts[8] = {0.001f, 0.005f, 0.002f, 0.006f, 0.003f, 0.007f, 0.004f, 0.008f};

		int tries = 0;
		int workingIndex = 0;
		while (workingIndex >= 0 && tries < maxLoops)
		{
			auto const& working = RegularScratch.Node(workingIndex);
			if (working.CellSlot == reinterpret_cast<Address>(toSlot) && working.CellHeight() == destHeight) break;
			auto const* workingFrom = reinterpret_cast<const Address*>(working.CellSlot);
			Address const curCell = workingFrom[0];
			if (!curCell) return noPath();
			auto const curCoords = Read<CellWord>(curCell, 0x24);
			int const fromIndex = curCoords.x + stride * curCoords.y;
			int const fromHeight = int(Read<signed char>(curCell, 0x11B));
			bool const fromUnderBridge = (Read<std::uint32_t>(curCell, 0x140) & 0x100u) != 0;
			short const fromTube = Read<short>(curCell, 0x116);
			int const faceLimit = (fromTube >= 0 && tubes) ? 9 : 8;
			int tempIndex = -1;
			float tempScore = 0.0f;
			for (int face = 0; face < faceLimit; ++face)
			{
				const Address* neighborSlot;
				if (face < 8)
				{
					if (static_cast<unsigned>(curCoords.x + AdjacentCellDx[face]) >= 512u || static_cast<unsigned>(curCoords.y + AdjacentCellDy[face]) >= 512u) continue;
					neighborSlot = workingFrom + offsets[face];
				}
				else
				{
					Address const tubeObj = tubes[fromTube];
					if (!tubeObj) continue;
					auto const exitCoords = Read<CellWord>(tubeObj, 0x28);
					if (!inMap(exitCoords)) continue;
					neighborSlot = &mapArray[(exitCoords.y << 9) + exitCoords.x];
				}
				Address const ncell = *neighborSlot;
				if (!ncell) continue;
				auto const nw = Read<CellWord>(ncell, 0x24);
				if (!inMap(nw)) continue;
				int const NodeIndex = face < 8 ? fromIndex + facingOffsets[face] : nw.x + stride * nw.y;
				if (static_cast<unsigned>(NodeIndex) >= static_cast<unsigned>(gridCells)) continue;
				std::uint32_t const nflags = Read<std::uint32_t>(ncell, 0x140);
				int const nheight = int(Read<signed char>(ncell, 0x11B));
				bool const baseLevel = !(nflags & 0x100u) || AbsValue(curHeight - nheight) <= 1;
				bool const isDestSlot = neighborSlot == toSlot;
				int* const visArr = baseLevel ? regVis : brVis;
				// Only the destination can end the search on a repeat visit.
				if (!isDestSlot && visArr[NodeIndex] == uniqueId) continue;

				const int zoneValue = nw.y * zoneStride + nw.x;
				int const zoneIndex = zoneValue < 0 ? 0 : (zoneValue >= cellZoneCount ? cellZoneCount - 1 : zoneValue);
				int const subzoneId = static_cast<int>(Read<std::uint16_t>(cellSubzones, static_cast<unsigned>(zoneIndex) * 10u));
				if (withHS && baseLevel && (subzoneId >= fineCount || fineFinalIds[subzoneId] != uniqueId) && Read<unsigned char>(ncell, 0x122) == 0) continue;
				float* const costArr = baseLevel ? regCost : brCost;
				if (visArr[NodeIndex] == uniqueId && working.MoveCost + 1.009 > double(costArr[NodeIndex])) continue;

				bool const flatGround = !fromUnderBridge && !(nflags & 0x100u) && fromTube < 0 && Read<short>(ncell, 0x116) < 0 && curHeight == fromHeight && curHeight == nheight && !isDestSlot && face < 8;
				if (flatGround && RegularScratch.IsFlatBlocked(NodeIndex, curHeight)) continue;
				int const move = canEnterFn(foot, ncell, face, curHeight, curCell, useLoco);
				if (move >= 7)
				{
					if (flatGround)
						RegularScratch.MarkFlatBlocked(NodeIndex, curHeight);
					else if (isDestSlot && !isPassive && AbsValue(curHeight - destHeight) <= 1)
						goto breakout;
					continue;
				}
				if (visArr[NodeIndex] == uniqueId) continue;

				float stepCost;
				if (face == 8)
				{
					const int stepX = AbsValue(curCoords.x - nw.x);
					const int stepY = AbsValue(curCoords.y - nw.y);
					stepCost = float(stepX > stepY ? stepX : stepY);
				}
				else if (move == 0 && baseLevel && !(nflags & 0x40000u))
				{
					stepCost = moveMul + facingCosts[face];
				}
				else
				{
					stepCost = float(getCostFn(astar, working.CellSlot, reinterpret_cast<Address>(neighborSlot),
											   !baseLevel, move, foot)) *
								   moveMul +
							   facingCosts[face];
				}
				int newHeight = nheight;
				if ((nflags & 0x100u) && ((fromUnderBridge && working.CellHeight() == fromHeight + 4) || (!fromUnderBridge && AbsValue((nheight - working.CellHeight()) + 3) <= 1))) newHeight += 4;

				float const newMoveCost = working.MoveCost + stepCost;
				int const dx = nw.x - toCoords.x, dy = nw.y - toCoords.y;
				float const newScore = newMoveCost + RegularSqrtLut.Lookup(dx * dx + dy * dy, sqrtTable);
				int const newIndex = RegularScratch.AllocNode(reinterpret_cast<Address>(neighborSlot), workingIndex,
															  newHeight, working.PathLength + 1, newMoveCost, newScore, static_cast<std::uint8_t>(face));
				if (newIndex < 0) return noPath();

				// Hold the lowest scoring neighbor for the next heap replacement.
				if (tempIndex < 0 || newScore < tempScore)
				{
					if (tempIndex >= 0) RegularScratch.Heap().Push(tempScore, static_cast<std::uint32_t>(tempIndex));
					tempIndex = newIndex;
					tempScore = newScore;
				}
				else
				{
					RegularScratch.Heap().Push(newScore, static_cast<std::uint32_t>(newIndex));
				}
				visArr[NodeIndex] = uniqueId;
				costArr[NodeIndex] = newMoveCost;
				int const hidx = Read<int>(astar, 0x6C);
				if (hidx >= 0 && hidx < 499 && subzoneId == int(hierPath0[hidx + 1]))
				{
					Write<int>(astar, hidx + 1, 0x6C);
					Write<CellWord>(astar, nw, 0x70);
				}
			}
			workingIndex = RegularScratch.Heap().ReplaceOrPop(tempIndex, tempScore);
			if (workingIndex >= 0)
			{
				curHeight = RegularScratch.Node(workingIndex).CellHeight();
				Write<int>(astar, curHeight, 0x30);
			}
			++tries;
		}

	breakout:
		if (tries == 10000 || workingIndex < 0 || tries == maxLoops || RegularScratch.Node(workingIndex).PathLength < 2) return noPath();

		auto const& fin = RegularScratch.Node(workingIndex);
		int const plen = fin.PathLength;
		int costIndex = static_cast<int>(fin.score);
		if (costIndex == 0) costIndex = 1;
		constexpr Address path = 0x0089A2D8u;
		constexpr Address heights = 0x0089A324u;
		Write<int>(path, costIndex, 4);
		Write<int>(path, plen, 8);
		Write<Address>(path, reinterpret_cast<Address>(moves), 12);
		Write<Address>(path, 0, 16);
		Write<Address>(path, heights, 20);
		Write<CellWord>(path, CellWord{0, 0}, 24);

		auto* cellHeights = reinterpret_cast<std::uint32_t*>(heights);
		int curIndex = workingIndex;
		for (int i = plen - 2; i >= 0; --i)
		{
			auto const& cn = RegularScratch.Node(curIndex);
			int const parentIndex = cn.parent();
			if (parentIndex >= 0)
			{
				if (i < 2000) cellHeights[i] = static_cast<std::uint32_t>(RegularScratch.Node(parentIndex).CellHeight());
				moves[i] = static_cast<int>(cn.StepFace());
			}
			curIndex = parentIndex;
			if (curIndex < 0) break;
		}
		moves[plen - 1] = -1;
		Write<CellWord>(path, fromCoords, 0);
		using PathPass = void(__thiscall*)(Address, Address, Address);
		reinterpret_cast<PathPass>(0x0042B210)(astar, path, foot);
		reinterpret_cast<PathPass>(0x0042B7F0)(astar, path, foot);
		R->EAX(path);
		return 0x0042A43Bu;
	}

	// AStarClass::HierarchicalBufferData::Nodes[10000]
	static constexpr int HierNodeLimit = 10000;

	struct HierHeapItem
	{
		float score;
		std::uint32_t NodeIndex;
	};

	// Four-ary open list with a stable (score bits, push sequence) key.
	// Equal scores leave in insertion order, matching the deterministic
	// tie-break used by the corridor search reference.
	class QuadHeap
	{
		struct Entry
		{
			std::uint64_t Key;
			HierHeapItem Item;
		};

		Entry* Entries = nullptr;
		std::uint32_t Pushes = 0;
		int ItemCount = 0;

		static bool ScoreKey(float score, std::uint32_t push, std::uint64_t& key)
		{
			if (!std::isfinite(score) || score < 0.0f)
				return false;

			if (score == 0.0f)
				score = 0.0f;

			std::uint32_t bits;
			std::memcpy(&bits, &score, sizeof(bits));
			key = (static_cast<std::uint64_t>(bits) << 32) | push;
			return true;
		}

		void SiftDown(std::uint64_t key, const HierHeapItem& item)
		{
			int hole = 0;

			for (;;)
			{
				const int first = hole * 4 + 1;

				if (first >= ItemCount)
					break;

				int child = first;
				std::uint64_t childKey = Entries[first].Key;
				const int limit = first + 4 < ItemCount ? first + 4 : ItemCount;

				for (int at = first + 1; at < limit; ++at)
				{
					if (Entries[at].Key < childKey)
					{
						child = at;
						childKey = Entries[at].Key;
					}
				}

				if (key < childKey)
					break;

				Entries[hole] = Entries[child];
				hole = child;
			}

			Entries[hole].Key = key;
			Entries[hole].Item = item;
		}

	public:
		static constexpr int MaxNodes = HierNodeLimit;

		~QuadHeap()
		{
			Release();
		}

		void Release()
		{
			if (Entries)
			{
				std::free(Entries);
				Entries = nullptr;
			}

			ItemCount = 0;
			Pushes = 0;
		}

		void Clear()
		{
			ItemCount = 0;
			Pushes = 0;
		}
		bool Empty() const
		{
			return ItemCount == 0;
		}

		void Push(float score, std::uint32_t idx)
		{
			if (ItemCount >= MaxNodes || Pushes == 0xFFFFFFFFu)
				return;

			if (!Entries)
			{
				Entries = static_cast<Entry*>(std::malloc(static_cast<size_t>(MaxNodes) * sizeof(Entry)));

				if (!Entries)
					return;
			}

			std::uint64_t key;

			if (!ScoreKey(score, Pushes, key))
				return;

			++Pushes;
			int hole = ItemCount++;
			const HierHeapItem item{ score, idx };

			while (hole > 0)
			{
				const int parent = (hole - 1) / 4;

				if (Entries[parent].Key < key)
					break;

				Entries[hole] = Entries[parent];
				hole = parent;
			}

			Entries[hole].Key = key;
			Entries[hole].Item = item;
		}

		HierHeapItem Pop()
		{
			if (Empty())
				return {};

			const HierHeapItem top = Entries[0].Item;
			const auto last = Entries[--ItemCount];

			if (ItemCount > 0)
				SiftDown(last.Key, last.Item);

			return top;
		}
	};

	using HierMinHeap = QuadHeap;

	class HierPathCache
	{
	public:
		static constexpr unsigned Slots = 512;

		struct Entry
		{
			std::uint64_t epoch = 0;
			int LevelCount = 0;
			int start = -1;
			int end = -1;
			int mzone = -1;
			int count = 0;
			bool ok = false;
			std::uint16_t path[500]{};
		};

		~HierPathCache()
		{
			Release();
		}

		void Release()
		{
			for (unsigned i = 0; i < 3; ++i)
			{
				if (Levels[i])
				{
					std::free(Levels[i]);
					Levels[i] = nullptr;
				}

				NextProbe[i] = 0;
			}

			LastFrame = -1;
		}

		void Sync(std::uint64_t epoch, int frame)
		{
			if (frame < LastFrame)
			{
				++LocalEpoch;
				Release();
			}

			LastFrame = frame;
			const auto keyEpoch = KeyEpoch(epoch);

			if (keyEpoch != CurrentEpoch)
			{
				CurrentEpoch = keyEpoch;
				NextProbe[0] = 0;
				NextProbe[1] = 0;
				NextProbe[2] = 0;
			}
		}

		const Entry* Find(int level, std::uint64_t epoch, int LevelCount, int start, int end, int mzone) const
		{
			if (level < 0 || level >= 3 || !Levels[level])
				return nullptr;

			const auto keyEpoch = KeyEpoch(epoch);

			if (keyEpoch != CurrentEpoch)
				return nullptr;

			const unsigned index = Index(start, end, mzone);

			for (unsigned probe = 0; probe < 2; ++probe)
			{
				const auto& slot = Levels[level][(index + probe) & (Slots - 1u)];

				if (slot.epoch == keyEpoch && slot.LevelCount == LevelCount && slot.start == start && slot.end == end && slot.mzone == mzone)
				{
					return &slot;
				}
			}

			return nullptr;
		}

		void Store(int level, std::uint64_t epoch, int LevelCount, int start, int end, int mzone,
				   bool ok, const std::uint16_t* path, int count)
		{
			if (level < 0 || level >= 3 || LevelCount <= 0 || (ok && (!path || count <= 0 || count > 500)))
			{
				return;
			}

			Sync(epoch, LastFrame);
			Entry* slots = Levels[level];

			if (!slots)
			{
				slots = static_cast<Entry*>(std::calloc(Slots, sizeof(Entry)));

				if (!slots)
					return;

				for (unsigned i = 0; i < Slots; ++i)
				{
					slots[i].start = -1;
					slots[i].end = -1;
					slots[i].mzone = -1;
				}

				Levels[level] = slots;
			}

			const unsigned index = Index(start, end, mzone);
			Entry* target = nullptr;

			for (unsigned probe = 0; probe < 2; ++probe)
			{
				auto& slot = slots[(index + probe) & (Slots - 1u)];

				if (slot.start == start && slot.end == end && slot.mzone == mzone && slot.LevelCount == LevelCount)
				{
					target = &slot;
					break;
				}

				if (!target && (slot.epoch != CurrentEpoch || !slot.LevelCount))
					target = &slot;
			}

			if (!target)
			{
				target = &slots[(index + NextProbe[level]) & (Slots - 1u)];
				NextProbe[level] ^= 1u;
			}

			target->epoch = CurrentEpoch;
			target->LevelCount = LevelCount;
			target->start = start;
			target->end = end;
			target->mzone = mzone;
			target->ok = ok;
			target->count = ok ? count : 0;

			if (ok)
			{
				for (int i = 0; i < count; ++i)
					target->path[i] = path[i];
			}
		}

	private:
		Entry* Levels[3] = {};
		unsigned NextProbe[3] = {};
		std::uint64_t LocalEpoch = 0;
		std::uint64_t CurrentEpoch = 0;
		int LastFrame = -1;

		std::uint64_t KeyEpoch(std::uint64_t epoch) const
		{
			return epoch ^ (LocalEpoch << 32);
		}

		static unsigned Index(int start, int end, int mzone)
		{
			return ((start * 73856093u) ^ (end * 19349663u) ^ (mzone * 83492791u)) & (Slots - 1u);
		}
	};

	struct HierLevel
	{
		int start;
		int end;
		int EntryCount;
		int bound;
		int* FinalIds;
		int* WorkingIds;
		float* costs;
		Address TrackVec;
	};

	struct HierNode
	{
		int parent;
		int subzone;
		float score;
		int depth;
	};

	static_assert(sizeof(HierNode) == 16);

	static HierMinHeap HierHeap;
	static HierPathCache HierCache;
	static std::uint64_t MapTopologyEpoch = 1;

	struct LongRouteEntry
	{
		std::uintptr_t Unit = 0;
		std::uintptr_t Navcom = 0;
		std::uintptr_t House = 0;
		int UniqueId = 0;
		int Mzone = -1;
		int Speed = -1;
		int LastFrame = -1;
		std::uint64_t Epoch = 0;
		short DestX = 0;
		short DestY = 0;
		int Length = 0;
		int Cursor = 0;
		std::int8_t Steps[512] = {};
		short Cx[512] = {};
		short Cy[512] = {};
	};

	class LongRouteCache
	{
	public:
		static constexpr unsigned Slots = 1024;

		~LongRouteCache()
		{
			Release();
		}

		void Release()
		{
			if (SlotsData)
			{
				std::free(SlotsData);
				SlotsData = nullptr;
			}

			LastFrame = -1;
		}

		void SyncFrame(int frame)
		{
			if (frame < LastFrame)
				Release();

			LastFrame = frame;
		}

		void Clear()
		{
			if (SlotsData)
			{
				for (unsigned i = 0; i < Slots; ++i)
					SlotsData[i].Unit = 0;
			}

			LastFrame = -1;
		}

		bool HasUnit(std::uintptr_t unit) const
		{
			if (!unit || !SlotsData)
				return false;

			const unsigned index = ((unit >> 4) ^ (unit >> 14)) & (Slots - 1u);

			for (unsigned probe = 0; probe < 4; ++probe)
			{
				if (SlotsData[(index + probe) & (Slots - 1u)].Unit == unit)
					return true;
			}

			return false;
		}

		void Invalidate(std::uintptr_t unit)
		{
			if (auto* entry = Lookup(unit, false))
				entry->Unit = 0;
		}

		void Store(std::uintptr_t unit, int uniqueId, std::uint64_t epoch, int frame, std::uintptr_t navcom,
				   std::uintptr_t house, short destX, short destY, int mzone, int speed,
				   short startX, short startY, const int* workpath, int maxLen)
		{
			SyncFrame(frame);

			if (!unit)
				return;

			const int limit = workpath ? (maxLen < 511 ? maxLen : 511) : 0;
			int valid = 0;

			while (valid < limit && static_cast<unsigned>(workpath[valid]) < 8u)
				++valid;

			if (valid < 24)
			{
				Invalidate(unit);
				return;
			}

			if (!SlotsData)
			{
				SlotsData = static_cast<LongRouteEntry*>(std::calloc(Slots, sizeof(LongRouteEntry)));

				if (!SlotsData)
					return;
			}

			LongRouteEntry* slot = Lookup(unit, true);

			if (!slot)
				return;

			auto& entry = *slot;
			entry.Unit = unit;
			entry.UniqueId = uniqueId;
			entry.Epoch = epoch;
			entry.LastFrame = frame;
			entry.Navcom = navcom;
			entry.House = house;
			entry.DestX = destX;
			entry.DestY = destY;
			entry.Mzone = mzone;
			entry.Speed = speed;
			entry.Length = valid;
			entry.Cursor = 0;
			entry.Cx[0] = startX;
			entry.Cy[0] = startY;

			for (int k = 0; k < valid; ++k)
			{
				const int dir = workpath[k];
				entry.Steps[k] = static_cast<std::int8_t>(dir);
				entry.Cx[k + 1] = static_cast<short>(entry.Cx[k] + AdjacentCellDx[dir]);
				entry.Cy[k + 1] = static_cast<short>(entry.Cy[k] + AdjacentCellDy[dir]);
			}
		}

		template <class ValidateStep>
		int TryTakeSegment(std::uintptr_t unit, int uniqueId, std::uint64_t epoch, int frame,
						   std::uintptr_t navcom, std::uintptr_t house, short destX, short destY,
						   int mzone, int speed, short curX, short curY, int* outPath24, ValidateStep validateStep)
		{
			SyncFrame(frame);
			LongRouteEntry* slot = Lookup(unit, false);

			if (!slot)
				return 0;

			auto& entry = *slot;
			const auto reject = [&]()
			{
				entry.Unit = 0;
				return 0;
			};

			if (!outPath24 || entry.UniqueId != uniqueId || entry.Epoch != epoch || entry.Navcom != navcom
				|| entry.House != house || entry.DestX != destX || entry.DestY != destY
				|| entry.Mzone != mzone || entry.Speed != speed
				|| static_cast<std::int64_t>(frame) - entry.LastFrame > 240)
			{
				return reject();
			}

			int match = -1;
			int last = entry.Length - 1;

			if (entry.Cursor + 32 < last)
				last = entry.Cursor + 32;

			for (int i = entry.Cursor + 1; i <= last; ++i)
			{
				if (entry.Cx[i] != curX || entry.Cy[i] != curY)
					continue;

				if (match != -1)
					return reject();

				match = i;
			}

			if (match == -1)
				return reject();

			const int remaining = entry.Length - match;

			if (remaining < 1)
				return reject();

			const int segment = remaining < 23 ? remaining : 23;

			for (int k = 0; k < segment; ++k)
			{
				const int i = match + k;

				if (!validateStep(k, entry.Cx[i + 1], entry.Cy[i + 1], int(entry.Steps[i])))
					return reject();
			}

			for (int k = 0; k < segment; ++k)
				outPath24[k] = static_cast<int>(entry.Steps[match + k]);

			outPath24[segment] = -1;
			entry.Cursor = match;
			entry.LastFrame = frame;
			return segment + 1;
		}

	private:
		LongRouteEntry* SlotsData = nullptr;
		int LastFrame = -1;

		LongRouteEntry* Lookup(std::uintptr_t unit, bool forStore)
		{
			if (!unit || !SlotsData)
				return nullptr;

			const unsigned index = ((unit >> 4) ^ (unit >> 14)) & (Slots - 1u);
			LongRouteEntry* replacement = nullptr;

			for (unsigned probe = 0; probe < 4; ++probe)
			{
				auto& slot = SlotsData[(index + probe) & (Slots - 1u)];

				if (slot.Unit == unit)
					return &slot;

				if (forStore && (!replacement || (replacement->Unit && (!slot.Unit || slot.LastFrame < replacement->LastFrame))))
					replacement = &slot;
			}

			return replacement;
		}
	};

	static LongRouteCache RouteCache;

	Address LongRouteCell(short x, short y)
	{
		using LookupCell = Address(__thiscall*)(Address, const CellWord*);
		CellWord cell{ x, y };
		const Address cptr = reinterpret_cast<LookupCell>(0x005657A0)(0x0087F7E8, &cell);

		if (!cptr || (Read<std::uint32_t>(cptr, 0x140) & 0x100u) != 0)
			return 0;

		return cptr;
	}

	bool EligibleLongRoute(Address foot, int pathOffset, int avoidance, short destX, short destY,
						   int& outMzone, int& outSpeed)
	{
		const int session = Read<int>(0x00A8B238);

		if ((session != 0 && session != 5) || !foot || pathOffset != 0 || avoidance != 0)
			return false;

		const Address vt = Read<Address>(foot);

		if (vt != 0x7F5C70 && vt != 0x7EB058)
			return false;

		if (vt == 0x7F5C70 && Read<Address>(foot, 0x6C8) != 0)
			return false;

		if (Read<unsigned char>(foot, 0x8C) != 0)
			return false;

		const Address tclass = Method<QueryType>(foot, 0x84)(foot);

		if (!tclass || Read<unsigned char>(tclass, 0xC94) != 0 || !LongRouteCell(destX, destY))
			return false;

		outMzone = Read<int>(tclass, 0x5B4);
		outSpeed = Read<int>(tclass, 0x67C);
		return true;
	}

	// Reuse a previously validated long route when the unit/house/destination
	// still match; any mismatch falls back to the original path reuse code.
	DEFINE_HOOK(0x4D3E2C, FootClass_BasicPathReuse_LongRouteCache, 0x7)
	{
		if (!R->EBP() || !R->ESP())
			return 0;

		const Address foot = R->EBP();
		const int pathOffset = static_cast<int>(R->EBX());
		const int avoidance = Read<int>(R->ESP(), 0x1FB8);
		const auto dest = Read<CellWord>(R->ESP(), 0x1FC0);

		if (!RouteCache.HasUnit(foot))
			return 0;

		int mzone = 0;
		int speed = 0;

		if (!EligibleLongRoute(foot, pathOffset, avoidance, dest.x, dest.y, mzone, speed))
		{
			RouteCache.Invalidate(foot);
			return 0;
		}

		using DestinationCoord = int(__thiscall*)(Address, int*, Address);
		int coord[3]{};
		Method<DestinationCoord>(foot, 0x4C)(foot, coord, 0);

		const short startX = static_cast<short>(coord[0] / 256);
		const short startY = static_cast<short>(coord[1] / 256);
		const auto validateStep = [foot](int step, short x, short y, int dir)
		{
			const Address cptr = LongRouteCell(x, y);

			if (!cptr)
				return false;

			using CanEnterCell = int(__thiscall*)(Address, Address, int, int, Address, bool);
			const int mv = Method<CanEnterCell>(foot, 0x1AC)(foot, cptr, dir, -1, 0, true);
			return step == 0 ? (mv == 0) : (mv == 0 || mv == 2 || mv == 6);
		};

		auto* outPath24 = reinterpret_cast<int*>(foot + 0x5E0u);
		const int segLen = RouteCache.TryTakeSegment(foot, Read<int>(foot, 0x10), MapTopologyEpoch,
			Read<int>(0x00A8ED84), Read<Address>(foot, 0x5A4), Read<Address>(foot, 0x21C),
			dest.x, dest.y, mzone, speed, startX, startY, outPath24, validateStep);

		if (segLen <= 0)
			return 0;

		struct RetailPathStruct
		{
			CellWord Start;
			int Cost;
			int Length;
			int* Moves;
			unsigned Reserved[4];
		};

		static_assert(offsetof(RetailPathStruct, Length) == 8 && sizeof(RetailPathStruct) == 0x20);
		static RetailPathStruct path{};
		path = { { startX, startY }, 1, segLen, outPath24, {} };
		const Address sentinel = reinterpret_cast<Address>(&path);
		Write<Address>(R->ESP(), sentinel, 0x14);
		R->EDI(sentinel);
		return 0x004D3EA5u;
	}

	// Store eligible long routes and invalidate stale entries when a route no
	// longer qualifies for caching.
	DEFINE_HOOK(0x4D3E7E, FootClass_BasicPathStore_LongRouteCache, 0x9)
	{
		if (!R->EBP() || !R->ESP())
			return 0;

		const int path1Len = Read<int>(R->ESP(), 0x54);
		const Address foot = R->EBP();

		if (path1Len <= 24)
		{
			if (RouteCache.HasUnit(foot))
				RouteCache.Invalidate(foot);

			return 0;
		}

		const int pathOffset = static_cast<int>(R->EBX());
		const int avoidance = Read<int>(R->ESP(), 0x1FB8);
		const auto dest = Read<CellWord>(R->ESP(), 0x1FC0);
		int mzone = 0;
		int speed = 0;

		if (!EligibleLongRoute(foot, pathOffset, avoidance, dest.x, dest.y, mzone, speed))
		{
			if (RouteCache.HasUnit(foot))
				RouteCache.Invalidate(foot);

			return 0;
		}

		const auto path1Start = Read<CellWord>(R->ESP(), 0x4C);
		const int* workpath = reinterpret_cast<const int*>(R->ESP() + 0x6Cu);
		RouteCache.Store(foot, Read<int>(foot, 0x10), MapTopologyEpoch, Read<int>(0x00A8ED84),
			Read<Address>(foot, 0x5A4), Read<Address>(foot, 0x21C),
			dest.x, dest.y, mzone, speed, path1Start.x, path1Start.y, workpath, path1Len);
		return 0;
	}

	int SearchHierLevel(const HierLevel& level, const HierLevel* coarser, int lvl, Address nodePool,
						int uniqueId, const int* passTable, Address house, double threatAvoidance)
	{
		static constexpr float passScore[8] = {1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f};
		using QueryThreat = int(__thiscall*)(Address, Address, int, int, int);
		auto& heap = HierHeap;
		heap.Clear();
		Write(nodePool, HierNode{-1, level.start, 0.0f, 0});
		int nodeCount = 1;
		level.WorkingIds[level.start] = uniqueId;
		level.costs[level.start] = 0.0f;
		heap.Push(0.0f, 0u);

		while (!heap.Empty())
		{
			const auto top = heap.Pop();
			const Address bestNode = nodePool + top.NodeIndex * sizeof(HierNode);
			const int fromSub = Read<int>(bestNode, 4);

			if (fromSub == level.end)
				return static_cast<int>(top.NodeIndex);

			if (top.score > level.costs[fromSub])
				continue;

			const int nextDepth = Read<int>(bestNode, 12) + 1;
			const Address fromTr = level.TrackVec + static_cast<unsigned>(fromSub) * 36u;
			const int connCount = Read<int>(fromTr, 0x10);
			const Address connVec = Read<Address>(fromTr, 0x04);

			if (!connVec)
				continue;

			for (int c = 0; c < connCount; ++c)
			{
				const Address connection = connVec + c * 8u;
				const int toSub = Read<int>(connection);

				if (static_cast<unsigned>(toSub) >= static_cast<unsigned>(level.bound))
					continue;

				const Address toTr = level.TrackVec + static_cast<unsigned>(toSub) * 36u;
				const int pass = Read<int>(toTr, 0x1C);

				if (static_cast<unsigned>(pass) >= 8u || passTable[pass] != 1)
					continue;

				if (coarser && pass != 1)
				{
					const int parentSub = Read<std::uint16_t>(toTr, 0x18);

					if (static_cast<unsigned>(parentSub) >= static_cast<unsigned>(coarser->EntryCount) || coarser->FinalIds[parentSub] != uniqueId)
					{
						continue;
					}
				}

				int threat = 0;

				if (threatAvoidance > 0.00001)
				{
					threat = static_cast<int>(reinterpret_cast<QueryThreat>(0x00585F40)(
												  0x0087F7E8, house, lvl, fromSub, toSub) *
											  threatAvoidance);
				}

				const double extra = Read<unsigned char>(connection, 4) ? 0.001 : 0.0;
				const float score = static_cast<float>(passScore[pass] + top.score + double(threat) + extra);

				if (level.WorkingIds[toSub] != uniqueId || level.costs[toSub] > score)
				{
					if (nodeCount >= HierNodeLimit)
						break;

					Write(nodePool + nodeCount * sizeof(HierNode),
						  HierNode{static_cast<int>(top.NodeIndex), toSub, score, nextDepth});
					heap.Push(score, static_cast<std::uint32_t>(nodeCount));
					level.WorkingIds[toSub] = uniqueId;
					level.costs[toSub] = score;
					++nodeCount;
				}
			}
		}

		return -1;
	}

	// Hierarchical subzone connectivities are cached; epoch changes from these
	// hooks invalidate cached paths when map topology or subzones change. A full
	// AStar reset also releases the scratch buffers so a map/save switch does not
	// retain their high-water memory.
	DEFINE_HOOK(0x42C1C0, AStarClass_Reset_HierCacheEpoch, 0x8)
	{
		++MapTopologyEpoch;
		RegularScratch.Release();
		HierCache.Release();
		RouteCache.Release();
		HierHeap.Release();
		return 0;
	}

	// Invalidate hierarchical path cache when a subzone is unregistered.
	DEFINE_HOOK(0x584E50, SubzoneClass_Unreg_HierCacheEpoch, 0x7)
	{
		++MapTopologyEpoch;
		return 0;
	}

	// Invalidate hierarchical path cache when a subzone is registered.
	DEFINE_HOOK(0x5851B0, SubzoneClass_Reg_HierCacheEpoch, 0x7)
	{
		++MapTopologyEpoch;
		return 0;
	}

	// Serial fast hierarchical path search with per-level subzone cache keyed by
	// map/house/subzone parameters; falls back when the engine layout is not eligible.
	DEFINE_HOOK(0x42C290, AStarClass_FindPathHierarchical_Fast, 0x6)
	{
		const Address astar = R->ECX();

		if (!astar || !R->ESP())
			return 0;

		const Address fromPtr = R->Stack<Address>(0x4);
		const Address toPtr = R->Stack<Address>(0x8);
		const int mzone = R->Stack<int>(0xC);
		const Address foot = R->Stack<Address>(0x10);

		if (!fromPtr || !toPtr || static_cast<unsigned>(mzone) >= 12u)
			return 0;

		for (unsigned lvl = 0; lvl < 3; ++lvl)
		{
			if (Read<int>(astar, 0x84u + lvl * 24u) != 0)
				return 0;
		}

		double threatAvoidance = 0.0;
		Address house = 0;

		if (foot)
		{
			threatAvoidance = reinterpret_cast<double(__thiscall*)(Address)>(0x004DC760)(foot);
			house = Read<Address>(foot, 0x21C);
		}

		const bool avoidThreats = threatAvoidance > 0.00001;
		const Address cellSubzones = Read<Address>(0x0087F858);
		const Address nodePool = Read<Address>(astar, 0x64);
		const int uniqueId = Read<int>(astar, 0x28);

		if (!cellSubzones || !nodePool)
			return 0;

		using CellIndex = int(__thiscall*)(Address, Address);
		const auto cellIndex = reinterpret_cast<CellIndex>(0x0056D3F0);
		const int fromIdx = cellIndex(0x0087F7E8, fromPtr);
		const int toIdx = cellIndex(0x0087F7E8, toPtr);

		if (fromIdx < 0 || toIdx < 0)
			return 0;

		HierLevel levels[3];

		for (unsigned lvl = 0; lvl < 3; ++lvl)
		{
			auto& level = levels[lvl];
			level.start = static_cast<int>(Read<std::uint16_t>(cellSubzones, fromIdx * 10u + lvl * 2u));
			level.end = static_cast<int>(Read<std::uint16_t>(cellSubzones, toIdx * 10u + lvl * 2u));
			level.FinalIds = Read<int*>(astar, 0x40u + lvl * 4u);
			level.WorkingIds = Read<int*>(astar, 0x4Cu + lvl * 4u);
			level.costs = Read<float*>(astar, 0x58u + lvl * 4u);
			level.TrackVec = Read<Address>(0x0087F878u + lvl * 24u);
			const int trackCount = Read<int>(0x0087F884u + lvl * 24u);
			level.EntryCount = Read<int>(0x0087F85Cu + lvl * 4u);
			level.bound = trackCount < level.EntryCount ? trackCount : level.EntryCount;

			if (!level.FinalIds || !level.WorkingIds || !level.costs || !level.TrackVec || level.start >= level.bound || level.end >= level.bound)
			{
				return 0;
			}
		}

		const auto epoch = MapTopologyEpoch;
		HierCache.Sync(epoch, Read<int>(0x00A8ED84));
		const auto* passTable = reinterpret_cast<const int*>(0x0082A594u + static_cast<unsigned>(mzone) * 32u);
		auto finish = [&](bool ok)
		{
			R->EAX(ok ? 1u : 0u);
			return 0x0042C8F5u;
		};

		for (int lvl = 2; lvl >= 0; --lvl)
		{
			const auto& level = levels[lvl];
			const int sSub = level.start;
			const int eSub = level.end;
			const int bound = level.bound;
			auto* finalIds = level.FinalIds;
			auto* outPath = reinterpret_cast<std::uint16_t*>(astar + 0xBCu + lvl * 1000u);
			auto* outCount = reinterpret_cast<int*>(astar + 0xC74u + lvl * 4u);
			finalIds[sSub] = uniqueId;
			finalIds[eSub] = uniqueId;

			if (sSub == eSub)
			{
				if (lvl == 0)
				{
					Write<int>(nodePool, 0, 0x0C);
					Write<int>(nodePool, sSub, 0x04);
				}

				outPath[0] = static_cast<std::uint16_t>(sSub);
				*outCount = 1;
				continue;
			}

			if (!avoidThreats)
			{
				if (const auto* hit = HierCache.Find(lvl, epoch, bound, sSub, eSub, mzone))
				{
					if (!hit->ok)
						return finish(false);

					for (int k = 0; k < hit->count; ++k)
					{
						const int sub = hit->path[k];

						if (sub >= bound)
							return finish(false);

						finalIds[sub] = uniqueId;
						outPath[k] = hit->path[k];
					}

					*outCount = hit->count;
					continue;
				}
			}

			int bestIdx = SearchHierLevel(level, lvl < 2 ? &levels[lvl + 1] : nullptr, lvl,
										  nodePool, uniqueId, passTable, house, threatAvoidance);

			if (bestIdx < 0)
			{
				if (!avoidThreats)
					HierCache.Store(lvl, epoch, bound, sSub, eSub, mzone, false, nullptr, 0);

				return finish(false);
			}

			const int pathCount = Read<int>(nodePool + bestIdx * sizeof(HierNode), 12) + 1;

			if (pathCount > 500)
				return finish(false);

			for (int k = pathCount - 1; k >= 0; --k)
			{
				const auto node = Read<HierNode>(nodePool + bestIdx * sizeof(HierNode));
				finalIds[node.subzone] = uniqueId;
				outPath[k] = static_cast<std::uint16_t>(node.subzone);
				bestIdx = node.parent;
			}

			*outCount = pathCount;

			if (!avoidThreats)
				HierCache.Store(lvl, epoch, bound, sSub, eSub, mzone, true, outPath, pathCount);
		}

		return finish(true);
	}

#pragma endregion

#pragma region General

	using AbstractVector = DynamicVectorClass<AbstractClass*>;

	// Fast SSE2 lookup in DynamicVectorClass; the search target is passed as const T&
	// (pointer-to-pointer), so dereference the stack slot before scanning.
	DEFINE_HOOK(0x4E0550, DynamicVectorClass_ID_FastFindPtr, 0x6)
	{
		GET(AbstractVector*, pThis, ECX);
		const auto pTarget = R->Stack<AbstractClass**>(0x4);

		if (!pThis || !pTarget)
			return 0;

		if (pThis->Count <= 0)
		{
			R->EAX(-1);
			return 0x4E0573;
		}

		if (!pThis->Items)
			return 0;

		const int index = FastFindPtr32(
			reinterpret_cast<const DWORD*>(pThis->Items), pThis->Count,
			reinterpret_cast<DWORD>(*pTarget));
		R->EAX(index);
		return 0x4E0573;
	}

	// Prefilter tracked objects before virtual Detach; building objects only need
	// the known track-anim fields checked.
	DEFINE_HOOK(0x725A2E, AnimClass_DetachAnim_Fast, 0x5)
	{
		const DWORD target = R->ESI();
		const bool all = (R->EDI() & 0xFF) != 0;

		if (!target)
			return 0;

		using DetachFn = void(__thiscall*)(DWORD, DWORD, bool);
		int count = *Make_Pointer<int>(0x00B0F5C8);
		const DWORD* vec = *Make_Pointer<const DWORD*>(0x00B0F5BC);

		if (!vec)
			return 0x725A47;

		for (int i = 0; i < count; ++i)
		{
			if (i + 4 < count && vec[i + 4])
			{
				const auto* next = reinterpret_cast<const char*>(vec[i + 4]);
				_mm_prefetch(next + 0x55C, _MM_HINT_T0);
				_mm_prefetch(next + 0x5C8, _MM_HINT_T0);
			}

			const DWORD obj = vec[i];

			if (!obj)
				continue;

			// Buildings must still receive the original Detach call: besides the
			// tracked animation fields, their virtual Detach also visits other
			// Techno fields (Target, attached effects, radio, etc.).
			const DWORD vtable = *Make_Pointer<DWORD>(obj);
			const auto detach = reinterpret_cast<DetachFn>(*Make_Pointer<DWORD>(vtable + 0x28));
			detach(obj, target, all);

			count = *Make_Pointer<int>(0x00B0F5C8);
			vec = *Make_Pointer<const DWORD*>(0x00B0F5BC);

			if (!vec)
				break;
		}

		return 0x725A47;
	}

	bool ObjectNeedsDetach(Address obj, Address target, unsigned rtti, bool all)
	{
		if (!obj || obj == target)
			return true;

		const Address vt = Read<Address>(obj);
		const Address detachFn = vt ? Read<Address>(vt, 0x28) : 0;

		const auto matches = [&](unsigned offset)
		{
			return Read<Address>(obj, offset) == target;
		};

		const auto objBase = [&]()
		{
			return matches(0x34) || (all && matches(0x30)) || matches(0x88);
		};

		const auto contains = [&](unsigned ptrOffset, unsigned countOffset)
		{
			const int count = Read<int>(obj, countOffset);

			if (count <= 0)
				return false;

			const Address* vec = Read<const Address*>(obj, ptrOffset);

			if (!vec)
				return true;

			for (int k = 0; k < count; ++k)
			{
				if (vec[k] == target)
					return true;
			}

			return false;
		};

		const auto vecContains = [&](unsigned baseOffset)
		{
			return contains(baseOffset + 0x04, baseOffset + 0x10);
		};

		const auto radioContains = [&]()
		{
			return all && contains(0xE4, 0xE8);
		};

		const auto technoNeeds = [&]()
		{
			if (objBase() || radioContains())
				return true;

			if (all && Read<Address>(obj, 0x118))
				return true;

			if (Read<unsigned char>(obj, 0x1D8) || Read<Address>(obj, 0x274) || Read<Address>(obj, 0x294)
				|| Read<Address>(obj, 0x2BC) || Read<Address>(obj, 0x2D0))
			{
				return true;
			}

			if (matches(0x11C) || matches(0x12C) || matches(0x130) || matches(0x1CC) || matches(0x1D0)
				|| matches(0x1D4) || matches(0x218) || matches(0x21C) || matches(0x278) || matches(0x2A8)
				|| matches(0x2AC) || matches(0x2B0) || matches(0x2B4) || matches(0x2B8) || matches(0x2C0)
				|| matches(0x2C8) || matches(0x2CC) || matches(0x2D4) || matches(0x2DC) || matches(0x2E0)
				|| matches(0x2E4) || matches(0x324) || matches(0x428) || matches(0x434) || matches(0x500))
			{
				return true;
			}

			for (unsigned slot = 0; slot < 8; ++slot)
			{
				if (matches(0x304u + slot * 4u))
					return true;
			}

			return vecContains(0x458) || vecContains(0x470);
		};

		const auto footNeeds = [&]()
		{
			if (technoNeeds() || Read<Address>(obj, 0x694))
				return true;

			return matches(0x5A4) || matches(0x5A8) || matches(0x5C8) || matches(0x5CC)
				|| matches(0x5D4) || matches(0x5D8) || vecContains(0x588) || vecContains(0x5AC);
		};

		switch (detachFn)
		{
		case 0x5F5230u:
			return objBase();
		case 0x71CFD0u:
			return objBase() || matches(0xC8);
		case 0x425150u:
			return objBase() || matches(0xC8) || matches(0xCC) || matches(0x17C) || matches(0x180);
		case 0x62FE90u:
			return objBase() || matches(0xAC) || matches(0xE0) || matches(0xE4)
				|| (rtti == 22 && Read<int>(obj, 0xCC) > 0);
		case 0x51AA10u:
			return footNeeds() || matches(0x6C0);
		case 0x7446E0u:
			return footNeeds() || matches(0x6C4) || matches(0x6C8);
		case 0x44E8F0u:
			if (rtti == 4)
				return BuildingTracksAnim(obj, target) || technoNeeds();

			if (technoNeeds())
				return true;

			return matches(0x520) || matches(0x524) || matches(0x540) || matches(0x548)
				|| matches(0x57C) || matches(0x584) || matches(0x5EC) || matches(0x5F0)
				|| matches(0x5F4) || matches(0x600) || matches(0x614)
				|| vecContains(0x66C) || vecContains(0x684);
		default:
			return true;
		}
	}

	void DetachTrackedObjects(Address target, unsigned rtti, bool all)
	{
		using DetachFn = void(__thiscall*)(Address, Address, bool);
		constexpr Address TrackerCount = 0x00B0F730;
		constexpr Address TrackerVec = 0x00B0F724;
		const int count = Read<int>(TrackerCount);
		const Address* vec = Read<const Address*>(TrackerVec);

		if (count <= 0 || !vec)
			return;

		for (int i = 0; i < Read<int>(TrackerCount); ++i)
		{
			const Address* live = Read<const Address*>(TrackerVec);

			if (!live)
				break;

			const Address obj = live[i];

			if (obj && ObjectNeedsDetach(obj, target, rtti, all))
				Method<DetachFn>(obj, 0x28)(obj, target, all);
		}
	}

	// Replace the full pointer-tracker scan with a filtered detach pass; specialized
	// RTTIs update their known reference lists directly, others use ObjectNeedsDetach.
	DEFINE_HOOK(0x72593E, AbstractClass_DetachBulletFast, 0x5)
	{
		const Address target = R->ESI();

		if (!target)
			return 0;

		const unsigned rtti = R->EBX();
		// Bullet is handled by the generic path: TechnoClass::Target (0x2B4) can
		// point to an interceptable bullet, and the generic pass notifies TechnoClass::Array.
		const bool specialized = rtti == 20 || rtti == 22 || rtti == 24 || rtti == 29 || rtti == 41;
		static bool Busy = false;

		if (Busy)
			return 0;

		Busy = true;

		struct BusyReset
		{
			bool& Flag;
			~BusyReset() { Flag = false; }
		} reset{ Busy };

		const bool all = (R->EDI() & 0xFFu) != 0;

		if (!specialized)
		{
			DetachTrackedObjects(target, rtti, all);
			return 0x00725961u;
		}

		using DetachFn = void(__thiscall*)(Address, Address, bool);

		const auto detachMatching = [&](Address list, auto matches)
		{
			int remaining = Read<int>(list, 0x10);

			while (remaining > 0)
			{
				const int live = Read<int>(list, 0x10);

				if (live < remaining)
					remaining = live;

				const Address* vec = Read<const Address*>(list, 4);

				if (remaining <= 0 || !vec)
					break;

				const Address obj = vec[--remaining];

				if (obj && matches(obj))
					Method<DetachFn>(obj, 0x28)(obj, target, all);
			}
		};

		const auto detach = [&](Address list, unsigned first, unsigned second)
		{
			detachMatching(list, [&](Address obj)
			{
				return !first
					|| Read<Address>(obj, first) == target
					|| Read<Address>(obj, second) == target;
			});
		};

		const auto detachAnimAttached = [&]()
		{
			if (Read<unsigned char>(target, 0x84) != 0)
				detach(0x00A8E9A8, 0, 0);
		};

		const auto detachCommon = [&]()
		{
			detach(0x0088A0F0, 0, 0);
			detach(0x008B40E8, 0, 0);
		};

		if (rtti == 24)
		{
			const Address source = Read<Address>(target, 0xE0);

			if (source)
			{
				Method<DetachFn>(source, 0x28)(source, target, all);
			}
			else
			{
				detachMatching(0x00A8EC78, [&](Address obj)
				{
					for (unsigned slot = 0; slot < 8; ++slot)
					{
						if (Read<Address>(obj, 0x304u + slot * 4u) == target)
							return true;
					}

					return false;
				});
			}
		}

		if (rtti == 22 || rtti == 41)
			detach(0x00A80208, 0, 0);

		detachAnimAttached();
		detachCommon();
		return 0x00725961u;
	}

	// Per-frame snapshot of candidate ground targets and their owner/rtti metadata.
	struct GroundFrameEntry
	{
		int Index;
		Address Object;
		int X;
		int Y;
		std::uint8_t Owner;
		std::uint8_t Rtti;
		std::uint8_t Flags;
	};

	std::uint8_t GroundRTTI(Address object)
	{
		switch (Read<Address>(object))
		{
		case 0x7F5C70: return 1;
		case 0x7E22A4: return 2;
		case 0x7E3EBC: return 6;
		case 0x7EB058: return 15;
		default: return 0;
		}
	}

	bool InvisibleBuilding(Address object, std::uint8_t rtti)
	{
		if (rtti != 6)
			return false;

		const Address btype = Read<Address>(object, 0x520);
		return btype && Read<unsigned char>(btype, 0x1701) != 0;
	}

	GroundFrameEntry ReadGroundFrameEntry(Address vec, int index)
	{
		const Address object = Read<Address>(vec, static_cast<unsigned>(index) * 4u);
		const GroundFrameEntry invalid{ index, object, 0, 0, 32, 0, 0 };

		if (!object || !RetailTechnoTable(object) || Method<Address>(object, 0x3C) != 0x6F9DC0)
			return invalid;

		if (Read<int>(object, 0x94) != 2 || Read<unsigned char>(object, 0x81) != 0
			|| Read<int>(object, 0x6C) <= 0 || Read<unsigned char>(object, 0x3D5) == 0)
		{
			return { -1, object, 0, 0, 0, 0, 0 };
		}

		const std::uint8_t rtti = GroundRTTI(object);

		if (InvisibleBuilding(object, rtti))
			return { -1, object, 0, 0, 0, 0, 0 };

		const Address house = Read<Address>(object, 0x21C);

		if (!house)
			return invalid;

		const int owner = Read<int>(house, 0x30);

		if (static_cast<unsigned>(owner) >= 32u)
			return invalid;

		std::uint8_t flags = Read<unsigned char>(object, 0x8C) ? 1u : 0u;

		if (Read<unsigned char>(object, 0x41A) || Read<unsigned char>(object, 0x41B))
			flags |= 2u;

		return {
			index, object, Read<int>(object, 0x9C), Read<int>(object, 0xA0),
			static_cast<std::uint8_t>(owner), rtti, flags
		};
	}

	// Cached ground-target list for the current frame, including per-owner tile masks.
	class GroundFrameCache
	{
		int CachedFrame = -1;
		int CachedCount = -1;
		Address CachedVec = 0;
		Address CachedFirst = 0;
		Address CachedMid = 0;
		Address CachedLast = 0;
		bool Valid = false;
		std::uint64_t Generation = 0;
		GroundFrameEntry* Scratch = nullptr;
		int ScratchCapacity = 0;
		std::uint32_t TileRows[32][32]{};

	public:
		~GroundFrameCache()
		{
			ReleaseStorage();
		}

		void ReleaseStorage()
		{
			if (Scratch)
			{
				std::free(Scratch);
				Scratch = nullptr;
			}

			ScratchCapacity = 0;
			CachedFrame = -1;
			CachedCount = -1;
			CachedVec = 0;
			CachedFirst = 0;
			CachedMid = 0;
			CachedLast = 0;
			Valid = false;
			++Generation;
			std::memset(TileRows, 0, sizeof(TileRows));
		}

		bool Matches(int frame, int count, Address vec, Address first, Address mid, Address last) const
		{
			return Valid && CachedFrame == frame && CachedCount == count && CachedVec == vec
				&& CachedFirst == first && CachedMid == mid && CachedLast == last;
		}

		void Invalidate()
		{
			Valid = false;
		}

		std::uint64_t PublishedGeneration() const
		{
			return Generation;
		}

		const GroundFrameEntry* EntryAt(int index) const
		{
			if (!Valid || index < 0 || index >= CachedCount)
				return nullptr;

			const GroundFrameEntry& entry = Scratch[index];
			return entry.Index == index ? &entry : nullptr;
		}

		bool Build(int frame, int count, Address vec, Address first, Address mid, Address last)
		{
			Invalidate();

			if (count < 0)
				return false;

			if (count > ScratchCapacity)
			{
				GroundFrameEntry* scratch = static_cast<GroundFrameEntry*>(
					std::realloc(Scratch, static_cast<std::size_t>(count) * sizeof(GroundFrameEntry)));

				if (!scratch)
					return false;

				Scratch = scratch;
				ScratchCapacity = count;
			}

			for (int i = 0; i < count; ++i)
			{
				const GroundFrameEntry entry = ReadGroundFrameEntry(vec, i);

				if (entry.Index < 0)
					Scratch[i].Index = -1;
				else if (entry.Owner >= 32)
					return false;
				else
					Scratch[i] = entry;
			}

			std::memset(TileRows, 0, sizeof(TileRows));

			for (int i = 0; i < count; ++i)
			{
				if (Scratch[i].Index < 0)
					continue;

				const GroundFrameEntry& entry = Scratch[i];
				int tx = entry.X >> 11;
				int ty = entry.Y >> 11;
				tx = tx < 0 ? 0 : (tx > 31 ? 31 : tx);
				ty = ty < 0 ? 0 : (ty > 31 ? 31 : ty);
				TileRows[entry.Owner][ty] |= std::uint32_t(1) << tx;
			}

			CachedFrame = frame;
			CachedCount = count;
			CachedVec = vec;
			CachedFirst = first;
			CachedMid = mid;
			CachedLast = last;
			++Generation;
			Valid = true;
			return true;
		}

		bool HasAnyInCellBox(std::uint32_t ownerMask, int cx, int cy, int padRadius) const
		{
			if (!Valid || !ownerMask || padRadius < 0)
				return false;

			int tx0 = (cx - padRadius) >> 3;
			int tx1 = (cx + padRadius) >> 3;
			int ty0 = (cy - padRadius) >> 3;
			int ty1 = (cy + padRadius) >> 3;

			tx0 = tx0 < 0 ? 0 : (tx0 > 31 ? 31 : tx0);
			tx1 = tx1 < 0 ? 0 : (tx1 > 31 ? 31 : tx1);
			ty0 = ty0 < 0 ? 0 : (ty0 > 31 ? 31 : ty0);
			ty1 = ty1 < 0 ? 0 : (ty1 > 31 ? 31 : ty1);

			const std::uint32_t rowMask = static_cast<std::uint32_t>(
				((std::uint64_t(1) << (tx1 - tx0 + 1)) - 1) << tx0);

			for (; ownerMask; ownerMask &= ownerMask - 1)
			{
				const int owner = FastCtz32(ownerMask);
				const auto* rows = TileRows[owner];

				for (int ty = ty0; ty <= ty1; ++ty)
				{
					if (rows[ty] & rowMask)
						return true;
				}
			}

			return false;
		}

		template <class Visit>
		int VisitHousesOrdered(std::uint32_t ownerMask, Visit visit) const
		{
			if (!Valid)
				return -1;

			for (int i = 0; i < CachedCount; ++i)
			{
				const GroundFrameEntry& entry = Scratch[i];

				if (entry.Index < 0)
					continue;

				if ((ownerMask & (std::uint32_t(1) << entry.Owner)) == 0)
					continue;

				if (!visit(entry))
					return entry.Index + 1;
			}

			return CachedCount;
		}
	};

	static GroundFrameCache GroundCache;
	static bool GroundScanBusy = false;

	constexpr Address GroundTechnosAddress = 0x00A8EC78;

	struct GroundRelations
	{
		std::uint32_t Allied = 0;
		std::uint32_t Permitted = 0;
	};

	struct GroundTileKey
	{
		int House = 0;
		Address Tclass = 0;
		int Method = 0;
		int Mask = 0;
		int Zone = 0;
		int Range = 0;
		int Tx = 0;
		int Ty = 0;
		bool EnemyOnly = false;
		bool Spiral = false;
	};

	struct GroundTileSlot
	{
		GroundTileKey Key{};
		int Frame = -1000;
		std::uint64_t Snapshot = 0;
		std::uint8_t Count = 0;
		Address Targets[4]{};
		int Indices[4]{};
	};

	struct GroundTileTop
	{
		std::uint8_t Count = 0;
		Address Targets[4]{};
		int Scores[4]{};
		int Indices[4]{};

		void Add(Address target, int score, int index = -1)
		{
			if (!target || (Count == 4 && score <= Scores[3]))
				return;

			int pos = 0;

			while (pos < Count && Targets[pos] != target)
				++pos;

			if (pos < Count)
			{
				if (score <= Scores[pos])
					return;
			}
			else if (pos == 4)
			{
				--pos;
			}
			else
			{
				++Count;
			}

			while (pos > 0 && score > Scores[pos - 1])
			{
				Targets[pos] = Targets[pos - 1];
				Scores[pos] = Scores[pos - 1];
				Indices[pos] = Indices[pos - 1];
				--pos;
			}

			Targets[pos] = target;
			Scores[pos] = score;
			Indices[pos] = index;
		}
	};

	// Short-lived cache of ground scan top-target results keyed by scan parameters.
	class GroundTileCache
	{
		GroundTileSlot* Slots = nullptr;

		bool EnsureSlots()
		{
			if (Slots)
				return true;

			Slots = static_cast<GroundTileSlot*>(std::calloc(256u, sizeof(GroundTileSlot)));
			return Slots != nullptr;
		}

		static unsigned Index(const GroundTileKey& key)
		{
			std::uint32_t hash = static_cast<std::uint32_t>(key.Tclass);

			auto mix = [&](int value)
			{
				hash = (hash ^ static_cast<std::uint32_t>(value)) * 16777619u;
			};

			mix(key.House);
			mix(key.Method);
			mix(key.Mask);
			mix(key.Zone);
			mix(key.Range);
			mix(key.Tx);
			mix(key.Ty);
			mix(static_cast<int>(key.EnemyOnly) | (static_cast<int>(key.Spiral) << 1));
			return (hash ^ (hash >> 16)) & 255u;
		}

		static bool KeyEqual(const GroundTileKey& a, const GroundTileKey& b)
		{
			return a.House == b.House && a.Tclass == b.Tclass && a.Method == b.Method
				&& a.Mask == b.Mask && a.Zone == b.Zone && a.Range == b.Range
				&& a.Tx == b.Tx && a.Ty == b.Ty && a.EnemyOnly == b.EnemyOnly && a.Spiral == b.Spiral;
		}

	public:
		~GroundTileCache()
		{
			Release();
		}

		void Release()
		{
			if (Slots)
			{
				std::free(Slots);
				Slots = nullptr;
			}
		}

		const GroundTileSlot* Find(const GroundTileKey& key, int frame, std::uint64_t snapshot, int maxAge = 2) const
		{
			if (!Slots)
				return nullptr;

			const GroundTileSlot& slot = Slots[Index(key)];
			return slot.Count > 0 && slot.Snapshot == snapshot && frame >= slot.Frame
				&& static_cast<std::int64_t>(frame) - slot.Frame <= maxAge
				&& KeyEqual(slot.Key, key) ? &slot : nullptr;
		}

		void Store(const GroundTileKey& key, int frame, std::uint64_t snapshot, const GroundTileTop& top)
		{
			if (!top.Count || !EnsureSlots())
				return;

			GroundTileSlot& slot = Slots[Index(key)];
			slot.Key = key;
			slot.Frame = frame;
			slot.Snapshot = snapshot;
			slot.Count = top.Count;

			for (unsigned i = 0; i < 4; ++i)
			{
				slot.Targets[i] = top.Targets[i];
				slot.Indices[i] = top.Indices[i];
			}
		}

		void Clear()
		{
			if (!Slots)
				return;

			for (unsigned i = 0; i < 256u; ++i)
				Slots[i] = {};
		}
	};

	static GroundTileCache GroundTiles;
	static int GroundTileLastFrame = -1;

	struct GroundScan
	{
		Address Attacker;
		Address Stack;
		Address AttackerTclass;
		int Method;
		int Mask;
		int Zone;
		int Range;
		Address Coord;
		bool Controlled;
		bool EnemyOnly;
		bool CheckRtti;
		bool RequireDiscovered;
		bool CheckZone;
		int AttackerMzone;
		Address BestObject;
		int BestScore;

		explicit GroundScan(REGISTERS* r, Address spiralType = 0, Address spiralCoord = 0)
			: Attacker(r->ESI()), Stack(r->ESP()),
			  AttackerTclass(spiralType ? spiralType : Performance::Method<QueryType>(Attacker, 0x84)(Attacker)),
			  Method(Read<int>(Stack, 0x70)), Mask(Read<int>(Stack, 0x14)),
			  Zone(spiralType ? -1 : Read<int>(Stack, 0x3C)),
			  Range(spiralType ? Read<int>(Stack, 0x2C) : -1),
			  Coord(spiralType ? spiralCoord : r->EBP()),
			  Controlled(Read<unsigned char>(Stack, 0x13) != 0),
			  EnemyOnly(Read<unsigned char>(Stack, 0x78) != 0),
			  BestObject(Read<Address>(Stack, 0x20)),
			  BestScore(Read<int>(Stack, 0x1C))
		{
			CheckRtti = (Mask & 2) == 0;
			const Address attackerHouse = Read<Address>(Attacker, 0x21C);
			RequireDiscovered = Read<int>(0x00A8B238) == 0 && attackerHouse
				&& reinterpret_cast<bool(__thiscall*)(Address)>(0x0050B6F0)(attackerHouse);
			CheckZone = Zone >= 0 && AttackerTclass;
			AttackerMzone = CheckZone ? Read<int>(AttackerTclass, 0x5B4) : -1;

			if (static_cast<unsigned>(AttackerMzone) >= 12u)
				CheckZone = false;
		}

		static int Count()
		{
			return Read<int>(GroundTechnosAddress, 0x10);
		}

		static Address ObjectAt(int i)
		{
			return Read<Address>(Read<Address>(GroundTechnosAddress, 4), static_cast<unsigned>(i) * 4u);
		}

		int QueryZone(int x, int y) const
		{
			short cell[2] = { static_cast<short>(x >> 8), static_cast<short>(y >> 8) };
			using QueryZoneFn = int(__thiscall*)(Address, const short*, int, bool);
			return reinterpret_cast<QueryZoneFn>(0x0056D230)(0x0087F7E8, cell, AttackerMzone, false);
		}

		bool AllowsFriendly() const
		{
			if (Controlled || Read<unsigned char>(Attacker, 0x298))
				return true;

			if (!AttackerTclass || Read<unsigned char>(AttackerTclass, 0x6C0))
				return true;

			using CombatDamage = int(__thiscall*)(Address, int);

			if (reinterpret_cast<CombatDamage>(0x6F3970)(Attacker, -1) < 0)
				return true;

			using HumanPlayer = bool(__thiscall*)(Address);
			return !reinterpret_cast<HumanPlayer>(0x50B730)(Read<Address>(Attacker, 0x21C))
				&& Performance::Method<QueryInt>(Attacker, 0x2C)(Attacker) == 15
				&& Read<unsigned char>(Read<Address>(Attacker, 0x6C0), 0xEC3) != 0;
		}

		bool Relations(GroundRelations& out) const
		{
			const Address house = Read<Address>(Attacker, 0x21C);

			if (!house)
				return false;

			const int id = Read<int>(house, 0x30);

			if (static_cast<unsigned>(id) >= 32u)
				return false;

			std::uint32_t allies = Read<std::uint32_t>(house, 0x5788);
			const bool alliesOnly = (Method & 0x4000) != 0;
			const int enemy = Read<int>(house, 0x5600);
			allies |= (std::uint32_t(1) << id);
			std::uint32_t owners = alliesOnly ? allies : 0xFFFFFFFFu;

			if (EnemyOnly)
				owners &= static_cast<unsigned>(enemy) < 32u ? (std::uint32_t(1) << enemy) : 0u;

			out.Allied = allies;
			out.Permitted = owners;
			return true;
		}

		unsigned Finish() const
		{
			Write(Stack, BestObject, 0x20);
			Write(Stack, BestScore, 0x1C);
			return 0x006F9DA1u;
		}

		unsigned Resume(REGISTERS* r, int index) const
		{
			Write(Stack, BestObject, 0x20);
			Write(Stack, BestScore, 0x1C);

			if (index >= Read<int>(GroundTechnosAddress, 0x10))
				return 0x006F9DA1u;

			r->EBX(index);
			r->EBP(Coord);
			return 0x006F9C7Au;
		}
	};

	inline void ScoreGroundTarget(GroundScan& scan, Address object, GroundTileTop* top = nullptr, int index = -1)
	{
		int value = 0;
		using CanTarget = bool(__thiscall*)(Address, int, int, int, Address, int&, int, Address);

		if (!reinterpret_cast<CanTarget>(0x6F7CA0)(scan.Attacker, scan.Method, scan.Mask,
			scan.Range, object, value, scan.Zone, scan.Coord))
		{
			return;
		}

		if (value > scan.BestScore)
		{
			scan.BestObject = object;
			scan.BestScore = value;
		}

		if (top)
			top->Add(object, value, index);
	}

	Address EnsureGroundFrameCache(int frame, int count)
	{
		if (frame < GroundTileLastFrame)
		{
			GroundTiles.Release();
			GroundCache.ReleaseStorage();
		}

		GroundTileLastFrame = frame;
		const Address vec = Read<Address>(GroundTechnosAddress, 4);

		if (!vec || count <= 0 || Read<int>(GroundTechnosAddress, 0x10) != count)
		{
			GroundCache.Invalidate();
			return 0;
		}

		const Address first = Read<Address>(vec);
		const Address mid = Read<Address>(vec, static_cast<unsigned>(count / 2) * 4u);
		const Address last = Read<Address>(vec, static_cast<unsigned>(count - 1) * 4u);

		if (GroundCache.Matches(frame, count, vec, first, mid, last))
			return vec;

		return GroundCache.Build(frame, count, vec, first, mid, last) ? vec : 0;
	}

	unsigned ScanGroundFrame(REGISTERS* r, GroundScan& scan, Address vec, int frame, int count, int padRadius = -1)
	{
		GroundRelations relations;

		if (!scan.Relations(relations))
			return 0;

		const std::uint32_t owners = relations.Permitted & (scan.AllowsFriendly() ? ~0u : ~relations.Allied);
		const bool spiral = padRadius >= 0;
		const int cx = spiral ? Read<short>(r->ESP(), 0x58) : Read<int>(scan.Attacker, 0x9C) >> 8;
		const int cy = spiral ? Read<short>(r->ESP(), 0x5A) : Read<int>(scan.Attacker, 0xA0) >> 8;

		auto unchanged = [&]()
		{
			return GroundScan::Count() == count && Read<Address>(GroundTechnosAddress, 4) == vec;
		};

		if (!unchanged())
		{
			GroundCache.Invalidate();
			return 0;
		}

		if (spiral && !GroundCache.HasAnyInCellBox(owners, cx, cy, padRadius))
			return 0x006F9DA1u;

		auto eligible = [&](const GroundFrameEntry& entry)
		{
			if (entry.Object == scan.Attacker)
				return false;

			if (spiral && (AbsValue((entry.X >> 8) - cx) > padRadius
				|| AbsValue((entry.Y >> 8) - cy) > padRadius))
			{
				return false;
			}

			if (scan.CheckRtti && entry.Rtti && ((1u << entry.Rtti) & static_cast<unsigned>(scan.Mask)) == 0)
				return false;

			if (scan.RequireDiscovered && entry.Rtti != 2 && (entry.Flags & 2u) == 0)
				return false;

			if (!spiral && (scan.Method & 0x9000) != 0 && entry.Rtti != 6)
				return false;

			if (scan.CheckZone && (entry.Rtti == 1 || entry.Rtti == 15) && (entry.Flags & 1u) == 0)
				return scan.QueryZone(entry.X, entry.Y) == scan.Zone;

			return true;
		};

		auto current = [&](const GroundFrameEntry& entry)
		{
			return unchanged()
				&& Read<Address>(vec, static_cast<unsigned>(entry.Index) * 4u) == entry.Object;
		};

		auto live = [](Address object)
		{
			return Read<int>(object, 0x6C) > 0 && Read<unsigned char>(object, 0x81) == 0
				&& Read<unsigned char>(object, 0x3D5) != 0;
		};

		const int session = Read<int>(0x00A8B238);
		const bool useTile = (session == 0 || session == 5) && scan.AttackerTclass
			&& !Read<unsigned char>(scan.AttackerTclass, 0x6B0) && (spiral || scan.BestObject == 0);
		GroundTileKey tileKey{};
		GroundTileTop tileTop{};
		const std::uint64_t snapshot = GroundCache.PublishedGeneration();

		if (useTile)
		{
			const Address house = Read<Address>(scan.Attacker, 0x21C);

			if (!house)
				return 0;

			tileKey.House = Read<int>(house, 0x30);
			tileKey.Tclass = scan.AttackerTclass;
			tileKey.Method = scan.Method;
			tileKey.Mask = scan.Mask;
			tileKey.Zone = scan.Zone;
			tileKey.Range = scan.Range;
			tileKey.Tx = cx >> 2;
			tileKey.Ty = cy >> 2;
			tileKey.EnemyOnly = scan.EnemyOnly;
			tileKey.Spiral = spiral;

			const GroundTileSlot* hit = scan.BestObject ? nullptr : GroundTiles.Find(tileKey, frame, snapshot);

			if (hit)
			{
				const Address previousObject = scan.BestObject;
				const int previousScore = scan.BestScore;

				for (unsigned i = 0; i < hit->Count; ++i)
				{
					const GroundFrameEntry* entry = GroundCache.EntryAt(hit->Indices[i]);

					if (!entry || entry->Object != hit->Targets[i]
						|| !(owners & (std::uint32_t(1) << entry->Owner)) || !eligible(*entry))
					{
						continue;
					}

					if (!current(*entry))
					{
						GroundCache.Invalidate();
						return 0;
					}

					if (!live(entry->Object))
						continue;

					ScoreGroundTarget(scan, entry->Object);

					if (!current(*entry))
					{
						GroundCache.Invalidate();
						return 0;
					}
				}

				const int vhpScan = Read<int>(scan.AttackerTclass, 0x394);
				const Address bestObject = scan.BestObject;

				if (bestObject && scan.BestScore > previousScore
					&& (vhpScan == 0 || Read<int>(bestObject, 0x70) > 0))
				{
					return spiral ? scan.Finish() : scan.Resume(r, count);
				}

				scan.BestObject = previousObject;
				scan.BestScore = previousScore;
			}
		}

		bool mutated = false, resumeCurrent = false;
		const int next = GroundCache.VisitHousesOrdered(owners, [&](const GroundFrameEntry& entry)
		{
			if (!eligible(entry))
				return true;

			if (!current(entry))
			{
				mutated = resumeCurrent = true;
				return false;
			}

			if (!live(entry.Object))
				return true;

			ScoreGroundTarget(scan, entry.Object, useTile ? &tileTop : nullptr, entry.Index);

			if (!unchanged())
			{
				mutated = true;
				return false;
			}

			return true;
		});

		if (next < 0)
			return 0;

		if (mutated || !unchanged())
		{
			GroundCache.Invalidate();

			if (spiral)
				return 0;

			return scan.Resume(r, next - static_cast<int>(resumeCurrent));
		}

		if (useTile && tileTop.Count)
			GroundTiles.Store(tileKey, frame, snapshot, tileTop);

		return spiral ? scan.Finish() : scan.Resume(r, count);
	}

	struct GroundScanGuard
	{
		GroundScanGuard() { GroundScanBusy = true; }
		~GroundScanGuard() { GroundScanBusy = false; }
	};

	// Serial ground-target scan using a cached visible-techno frame snapshot.
	DEFINE_HOOK(0x6F9C7A, TacticalClass_GroundScan_Fast, 0x6)
	{
		if (!R->ESI() || !R->ESP() || R->EBX() != 0 || GroundScanBusy)
			return 0;

		if (!RetailTechnoTable(R->ESI()))
			return 0;

		const int count = Read<int>(GroundTechnosAddress, 0x10);

		if (count <= 0)
			return 0;

		GroundScanGuard guard;
		GroundScan scan(R);
		const int frame = Read<int>(0x00A8ED84);
		const Address vec = EnsureGroundFrameCache(frame, count);

		if (!vec)
			return 0;

		return ScanGroundFrame(R, scan, vec, frame, count);
	}

	// Ground spiral scan fast path driven by the cached frame snapshot and tile cache;
	// unsupported range/attacker states fall back to the retail spiral loop.
	DEFINE_HOOK(0x6F93A1, TacticalClass_GroundSpiralSkip_Fast, 0x6)
	{
		if (!R->ESI() || !R->ESP() || GroundScanBusy)
			return 0;

		const int crange = Read<int>(R->ESP(), 0x38);

		if (crange < 2 || crange > INT32_MAX - 32768 - 6)
			return 0;

		const Address attacker = R->ESI();

		if (!RetailTechnoTable(attacker))
			return 0;

		GroundScanGuard guard;
		const Address tclass = Method<QueryType>(attacker, 0x84)(attacker);

		if (!tclass || Read<unsigned char>(tclass, 0x6B0) != 0)
			return 0;

		const Address house = Read<Address>(attacker, 0x21C);

		if (!house)
			return 0;

		using HumanPlayer = bool(__thiscall*)(Address);
		const bool human = reinterpret_cast<HumanPlayer>(0x0050B730)(house);

		if (!human && Read<Address>(R->ESP(), 0x20) == 0)
		{
			const Address rules = Read<Address>(0x008871E0);
			const int diff = Read<int>(house, 0x184);

			if (!rules || static_cast<unsigned>(diff) >= 3u
				|| Read<unsigned char>(rules, 0x1581u + static_cast<unsigned>(diff) * 0x50u) != 0)
			{
				return 0;
			}
		}

		const int frame = Read<int>(0x00A8ED84);
		const int count = GroundScan::Count();
		const Address vec = EnsureGroundFrameCache(frame, count);

		if (!vec)
			return 0;

		int zeroCoord[3]{};
		GroundScan scan(R, tclass, reinterpret_cast<Address>(zeroCoord));
		return ScanGroundFrame(R, scan, vec, frame, count, crange + 6);
	}

#pragma endregion

}
