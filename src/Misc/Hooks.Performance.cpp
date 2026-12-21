#include <Phobos.h>

#include <AbstractClass.h>
#include <ArrayClasses.h>
#include <BasicStructures.h>
#include <GeneralDefinitions.h>
#include <Surface.h>
#include <Utilities/Macro.h>

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstring>
#include <emmintrin.h>
#include <intrin.h>
#include <vector>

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

				if (!RectValid(r) || r.X >= ax1 || area.X >= r.X + r.Width
					|| r.Y >= ay1 || area.Y >= r.Y + r.Height)
				{
					continue;
				}

				const auto inter = RectIntersect(r, area);

				if (inter.X == area.X && inter.Y == area.Y
					&& inter.Width == area.Width && inter.Height == area.Height)
				{
					if (!refresh || vec[i].Refresh != 0)
						return true;
				}
				else if (inter.X == r.X && inter.Y == r.Y
					&& inter.Width == r.Width && inter.Height == r.Height)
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

			vec[count++] = { area, static_cast<unsigned char>(refresh), {} };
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
			if (!dst || width <= 0 || width > 65536 || height <= 0 || height > 65536
				|| (bpp != 1 && bpp != 2) || pitch < width * bpp)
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
			std::vector<WORD> Stamps;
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

				if (Stamps.empty())
				{
					try
					{
						Stamps.resize(512u * 512u);
					}
					catch (...)
					{
						return -1;
					}
				}

				if (radar != LastRadar || count == 0 || count < LastCount)
				{
					if (++Generation == 0)
					{
						std::fill(Stamps.begin(), Stamps.end(), static_cast<WORD>(0));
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
		if (!Phobos::Config::FastVectorFind)
			return 0;

		GET(AbstractVector*, pThis, ECX);
		const auto pTarget = R->Stack<AbstractClass*>(0x4);

		if (!pThis || !pTarget)
			return 0;

		if (pThis->Count <= 0)
		{
			R->EAX(-1);
			return 0x4E0573;
		}

		const int index = FastFindPtr32(
			reinterpret_cast<const DWORD*>(pThis->Items), pThis->Count,
			reinterpret_cast<DWORD>(pTarget));
		R->EAX(index);
		return 0x4E0573;
	}

	DEFINE_HOOK(0x6D2790, TacticalClass_RegisterDirtyArea_Fast, 0x9)
	{
		if (!Phobos::Config::FastDirtyArea)
			return 0;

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
		if (!Phobos::Config::FastSurfaceFill)
			return 0;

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
		if (!Phobos::Config::FastBufferClear)
			return 0;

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
		if (!Phobos::Config::FastBufferClear)
			return 0;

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
		if (!Phobos::Config::FastRadar)
			return 0;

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

				if (table)
					a = table[(static_cast<unsigned>(p) << 8) + a];
				else
					a = static_cast<WORD>(std::min(255, static_cast<int>(p) * static_cast<int>(a) / 127));
			};

			const uintptr_t start = reinterpret_cast<uintptr_t>(alphaPtr);
			const uint64_t pitch = static_cast<uint64_t>(width) + alphaSkip;

			if (alphaSkip >= 0 && start < alphaEnd
				&& (static_cast<uint64_t>(height) * pitch + 2u) * 2u < alphaEnd - start)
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
					drawPixel(*alphaPtr, *shapePtr++, nullptr);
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

			return ReadField32(bldg, 0x12C) == target
				|| ReadField32(bldg, 0x130) == target
				|| ReadField32(bldg, 0x1D4) == target
				|| ReadField32(bldg, 0x2C8) == target;
		}
	}

	DEFINE_HOOK(0x421579, AlphaShapeClass_Draw_All_Fast, 0x5)
	{
		if (!Phobos::Config::FastAlphaShapes)
			return 0;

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
		if (!Phobos::Config::DetachAnimFast)
			return 0;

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
