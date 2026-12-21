#include <Phobos.h>

#include <AbstractClass.h>
#include <ArrayClasses.h>
#include <BasicStructures.h>
#include <GeneralDefinitions.h>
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

		class RadarDirtyDeduper
		{
			WORD* Stamps = nullptr;
			WORD Generation = 1;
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

				if (!Stamps)
				{
					Stamps = static_cast<WORD*>(std::calloc(512u * 512u, sizeof(WORD)));

					if (!Stamps)
						return -1;
				}

				if (radar != LastRadar || count == 0 || count < LastCount)
				{
					if (++Generation == 0)
					{
						for (unsigned i = 0; i < 512u * 512u; ++i)
							Stamps[i] = 0;

						Generation = 1;
					}

					LastRadar = radar;
					LastCount = 0;
				}

				for (; LastCount < count; ++LastCount)
				{
					const int prior = Index(vec[LastCount]);

					if (prior >= 0)
						Stamps[prior] = Generation;
				}

				if (Stamps[idx] == Generation)
					return 1;

				if (count == cap)
				{
					LastCount = INT_MAX;
					return -1;
				}

				vec[count++] = packedCell;
				Stamps[idx] = Generation;
				LastCount = count;
				return 2;
			}
		};

		RadarDirtyDeduper RadarDedup;
	}

	using AbstractVector = DynamicVectorClass<AbstractClass*>;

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

	DEFINE_HOOK(0x7BB161, XSurface_FillRect_Fast, 0x7)
	{
		GET(Surface*, pSurface, EDI);
		GET(void*, pBuffer, ESI);

		if (!pSurface || !pBuffer || !R->EBP())
			return 0;

		const DWORD vtable = *Make_Pointer<DWORD>(reinterpret_cast<uintptr_t>(pSurface));

		if (vtable != 0x7E2070 && vtable != 0x7E85D4)
			return 0;

		if (vtable == 0x7E85D4 && *Make_Pointer<unsigned char>(reinterpret_cast<uintptr_t>(pSurface) + 0x18))
			return 0;

		const int bpp = pSurface->GetBytesPerPixel();
		const int width = R->Base<int>(-0x24);
		const int height = R->Base<int>(-0x20);
		const int pitch = R->Base<int>(0x0C);
		const int color = R->Base<int>(0x10);

		if (FastFillRowsSerial(reinterpret_cast<unsigned char*>(pBuffer), pitch, width, height, bpp, color))
			return 0x7BB31C;

		return 0;
	}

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

	namespace
	{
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

			if (*Make_Pointer<DWORD>(obj) == 0x7E3EBC && !BuildingTracksAnim(obj, target))
				continue;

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
}

namespace Performance
{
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

	struct RegularPathNode
	{
		std::uint32_t CellSlot;
		int parent;
		int CellHeight;
		int PathLength;
		float MoveCost;
		float score;
		std::uint8_t StepFace;
	};

	class RegularMinHeap
	{
	public:
		static constexpr int MaxNodes = 131072;
		struct Item
		{
			float score;
			std::uint32_t NodeIndex;
		};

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
		std::uint32_t* BlockedStamp = nullptr;
		std::int16_t* BlockedHeight = nullptr;
		int BlockedCapacity = 0;
		std::uint32_t Stamp = 0;

	public:
		RegularMinHeap MinHeap;

		bool Reset(int gridCells)
		{
			if (gridCells < 0) return false;
			if (!Nodes)
			{
				Nodes = static_cast<RegularPathNode*>(std::malloc(RegularMinHeap::MaxNodes * sizeof(RegularPathNode)));
				if (!Nodes) return false;
			}

			MinHeap.Clear();

			if (gridCells > BlockedCapacity)
			{
				auto* newStamp = static_cast<std::uint32_t*>(std::realloc(BlockedStamp, static_cast<std::size_t>(gridCells) * sizeof(std::uint32_t)));
				if (!newStamp) return false;
				BlockedStamp = newStamp;

				auto* newHeight = static_cast<std::int16_t*>(std::realloc(BlockedHeight, static_cast<std::size_t>(gridCells) * sizeof(std::int16_t)));
				if (!newHeight) return false;
				BlockedHeight = newHeight;

				std::memset(BlockedStamp + BlockedCapacity, 0, static_cast<std::size_t>(gridCells - BlockedCapacity) * sizeof(std::uint32_t));
				std::memset(BlockedHeight + BlockedCapacity, 0, static_cast<std::size_t>(gridCells - BlockedCapacity) * sizeof(std::int16_t));
				BlockedCapacity = gridCells;
			}

			ActiveNodes = 0;

			if (++Stamp == 0)
			{
				for (int i = 0; i < BlockedCapacity; ++i)
					BlockedStamp[i] = 0;

				Stamp = 1;
			}

			return true;
		}

		int AllocNode(const RegularPathNode& node = {})
		{
			if (ActiveNodes >= RegularMinHeap::MaxNodes) return -1;
			Nodes[ActiveNodes] = node;
			return ActiveNodes++;
		}

		int AllocNode(std::uint32_t CellSlot, int parent, int CellHeight, int PathLength,
					  float MoveCost, float score, std::uint8_t StepFace)
		{
			return AllocNode({CellSlot, parent, CellHeight, PathLength, MoveCost, score, StepFace});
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
			return idx >= 0 && idx < BlockedCapacity && BlockedStamp[idx] == Stamp && BlockedHeight[idx] == height;
		}

		void MarkFlatBlocked(int idx, int height)
		{
			if (idx < 0 || idx >= BlockedCapacity || height < INT16_MIN || height > INT16_MAX) return;
			BlockedStamp[idx] = Stamp;
			BlockedHeight[idx] = static_cast<std::int16_t>(height);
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
			if (foot)
				reinterpret_cast<void(__thiscall*)(Address, Address)>(0x0042ACF0)(astar, foot);
		}
	};

	static RegularPathScratch RegularScratch;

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
			if (working.CellSlot == reinterpret_cast<Address>(toSlot) && working.CellHeight == destHeight) break;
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
				if ((nflags & 0x100u) && ((fromUnderBridge && working.CellHeight == fromHeight + 4) || (!fromUnderBridge && AbsValue((nheight - working.CellHeight) + 3) <= 1))) newHeight += 4;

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
				curHeight = RegularScratch.Node(workingIndex).CellHeight;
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
			int const parentIndex = cn.parent;
			if (parentIndex >= 0)
			{
				if (i < 2000) cellHeights[i] = static_cast<std::uint32_t>(RegularScratch.Node(parentIndex).CellHeight);
				moves[i] = static_cast<int>(cn.StepFace);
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

	struct HierHeapItem
	{
		float score;
		std::uint32_t NodeIndex;
	};

	class HierMinHeap
	{
		HierHeapItem* Items = nullptr;
		unsigned ItemCount = 0;

	public:
		static constexpr int MaxNodes = 131072;

		void Clear()
		{
			ItemCount = 0;
		}
		bool Empty() const
		{
			return ItemCount == 0;
		}

		void Push(float score, std::uint32_t idx)
		{
			if (ItemCount >= MaxNodes)
				return;

			if (!Items)
			{
				Items = static_cast<HierHeapItem*>(std::malloc(static_cast<size_t>(MaxNodes) * sizeof(HierHeapItem)));

				if (!Items)
					return;
			}

			unsigned pos = ItemCount++;

			while (pos)
			{
				const unsigned parent = (pos - 1) / 2;

				if (!(score < Items[parent].score))
					break;

				Items[pos] = Items[parent];
				pos = parent;
			}

			Items[pos] = {score, idx};
		}

		HierHeapItem Pop()
		{
			if (Empty())
				return {};

			const auto top = Items[0];
			const auto tail = Items[--ItemCount];
			unsigned pos = 0;

			while (pos * 2 + 1 < ItemCount)
			{
				unsigned child = pos * 2 + 1;

				if (child + 1 < ItemCount && Items[child + 1].score < Items[child].score)
					++child;

				if (!(Items[child].score < tail.score))
					break;

				Items[pos] = Items[child];
				pos = child;
			}

			Items[pos] = tail;
			return top;
		}
	};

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

		void Sync(std::uint64_t epoch, int frame)
		{
			if (frame < LastFrame)
				++LocalEpoch;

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
			if (SlotsData)
				std::free(SlotsData);
		}

		void SyncFrame(int frame)
		{
			if (frame < LastFrame)
				Clear();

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
					const int parentSub = Read<short>(toTr, 0x18);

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
					if (nodeCount >= HierMinHeap::MaxNodes)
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

	DEFINE_HOOK(0x42C1C0, AStarClass_Reset_HierCacheEpoch, 0x8)
	{
		++MapTopologyEpoch;
		return 0;
	}

	DEFINE_HOOK(0x584E50, SubzoneClass_Unreg_HierCacheEpoch, 0x7)
	{
		++MapTopologyEpoch;
		return 0;
	}

	DEFINE_HOOK(0x5851B0, SubzoneClass_Reg_HierCacheEpoch, 0x7)
	{
		++MapTopologyEpoch;
		return 0;
	}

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
				|| matches(0x2AC) || matches(0x2B0) || matches(0x2B4) || matches(0x2B8) || matches(0x2C8)
				|| matches(0x2CC) || matches(0x2D4) || matches(0x2E0) || matches(0x2E4) || matches(0x324)
				|| matches(0x428) || matches(0x434) || matches(0x500))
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

	DEFINE_HOOK(0x72593E, AbstractClass_DetachBulletFast, 0x5)
	{
		const Address target = R->ESI();

		if (!target)
			return 0;

		const unsigned rtti = R->EBX();
		const bool specialized = rtti == 8 || rtti == 20 || rtti == 22 || rtti == 24 || rtti == 29 || rtti == 41;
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

		if (rtti == 8)
		{
			detach(0x00A8E9A8, 0x17C, 0xCC);
			detach(0x00A8ED40, 0xB0, 0x10C);
			detach(0x00A80208, 0, 0);
		}
		else
		{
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
		}

		detachCommon();
		return 0x00725961u;
	}

	DEFINE_HOOK(0x46B050, BulletClass_CreateFast, 0x6)
	{
		if (!R->ESP())
			return 0;

		static IClassFactory* Factory = nullptr;
		static bool Probed = false;

		if (!Probed)
		{
			Probed = true;
			const HMODULE Ole32 = GetModuleHandleW(L"ole32.dll");

			if (!Ole32)
				return 0;

			const auto coGetClassObject = reinterpret_cast<decltype(&CoGetClassObject)>(
				GetProcAddress(Ole32, "CoGetClassObject"));

			if (!coGetClassObject)
				return 0;

			const HRESULT hr = coGetClassObject(*reinterpret_cast<const CLSID*>(0x007E96E0), 7u,
				nullptr, IID_IClassFactory, reinterpret_cast<void**>(&Factory));

			if (FAILED(hr))
				Factory = nullptr;
		}

		if (!Factory)
			return 0;

		void* unk = nullptr;
		const HRESULT hr = Factory->CreateInstance(nullptr,
			*reinterpret_cast<const IID*>(0x007F7C90), &unk);

		if (FAILED(hr) || !unk)
			return 0;

		using ConstructFn = void(__thiscall*)(void*, Address, Address, Address, int, Address, int, int);
		reinterpret_cast<ConstructFn>(0x004664C0)(unk, R->ECX(), R->EDX(),
			Read<Address>(R->ESP(), 0x04), Read<int>(R->ESP(), 0x08),
			Read<Address>(R->ESP(), 0x0C), Read<int>(R->ESP(), 0x10), Read<int>(R->ESP(), 0x14));
		R->EAX(reinterpret_cast<Address>(unk));
		return 0x0046B0B1u;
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

	struct SightRingEntry
	{
		short dx, dy, occX, occY;
		std::uint8_t reqSight;
	};

	const SightRingEntry* SightRingTable(int& outMaxOcc)
	{
		static SightRingEntry Table[369]{};
		static int MaxOcc = 0;
		static bool Initialized = false;

		if (Initialized)
		{
			outMaxOcc = MaxOcc;
			return Table;
		}

		if (Read<std::uint32_t>(0x00ABD494) == 0)
			return nullptr;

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

	struct IonSpan
	{
		std::uint16_t y, x0, x1;
	};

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

	class IonBlastDedupSet
	{
		struct Slot
		{
			unsigned Stamp = 0;
			int Life = 0, X = 0, Y = 0;
		};

		Slot Slots[256]{};
		unsigned Stamp = 1;

	public:
		void BeginFrame()
		{
			if (++Stamp == 0)
			{
				for (auto& slot : Slots)
					slot = {};

				Stamp = 1;
			}
		}

		bool SeenOrInsert(int lifetime, int px, int py)
		{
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
}
