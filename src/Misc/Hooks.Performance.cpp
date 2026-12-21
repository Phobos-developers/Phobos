#include <Phobos.h>

#include <AbstractClass.h>
#include <ArrayClasses.h>
#include <BasicStructures.h>
#include <GeneralDefinitions.h>
#include <Surface.h>
#include <Utilities/Macro.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <climits>
#include <cmath>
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

namespace PerformancePath
{
	using Address = DWORD;
	using QueryInt = int (__thiscall*)(Address);
	using QueryType = Address (__thiscall*)(Address);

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

inline float RetailFastSqrtFromTable(std::uint32_t d2, const std::uint32_t *tab) {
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

class RetailFastSqrtLut {
    std::array<float, 4096> small_{};
    bool ready_ = false;

public:
    float Lookup(int d2, const std::uint32_t *tab) {
        if (!ready_) {
            for (std::uint32_t i = 0; i < small_.size(); ++i)
                small_[i] = RetailFastSqrtFromTable(i, tab);
            ready_ = true;
        }
        if (static_cast<unsigned>(d2) < 4096u) return small_[d2];
        return RetailFastSqrtFromTable(static_cast<std::uint32_t>(d2), tab);
    }
};

struct RegularPathNode {
    std::uint32_t cell_slot;
    int parent;
    int cell_height;
    int path_len;
    float move_cost;
    float score;
    std::uint8_t step_face;
};

class RegularMinHeap {
public:
    static constexpr int MaxNodes = 65536;
    struct Item {
        float score;
        std::uint32_t node_idx;
    };

    void Clear() {
        if (items_.empty()) items_.resize(MaxNodes + 1);
        size_ = 0;
    }
    bool Empty() const { return size_ == 0; }
    int Size() const { return size_; }

    void Push(float score, std::uint32_t idx) {
        if (size_ >= MaxNodes) return;
        if (items_.empty()) Clear();
        int pos = ++size_;
        while (pos > 1 && score < items_[pos / 2].score) {
            items_[pos] = items_[pos / 2];
            pos /= 2;
        }
        items_[pos] = {score, idx};
    }

    int Pop() {
        if (Empty()) return -1;
        int const result = static_cast<int>(items_[1].node_idx);
        auto const tail = items_[size_--];
        if (!Empty()) SiftDown(tail);
        return result;
    }

    int ReplaceOrPop(int candidate_idx, float candidate_score) {
        if (candidate_idx < 0) return Pop();
        if (Empty() || candidate_score < items_[1].score) return candidate_idx;
        int const result = static_cast<int>(items_[1].node_idx);
        SiftDown({candidate_score, static_cast<std::uint32_t>(candidate_idx)});
        return result;
    }

private:
    std::vector<Item> items_;
    int size_ = 0;

    void SiftDown(Item item) {
        int pos = 1;
        while (pos * 2 <= size_) {
            int child = pos * 2;
            if (child < size_ && !(items_[child].score <= items_[child + 1].score)) ++child;
            if (!(items_[child].score < item.score)) break;
            items_[pos] = items_[child];
            pos = child;
        }
        items_[pos] = item;
    }
};

class RegularPathScratch {
    std::vector<RegularPathNode> nodes_;
    int active_nodes_ = 0;
    std::vector<std::uint32_t> blocked_stamp_;
    std::vector<std::int16_t> blocked_height_;
    std::uint32_t stamp_ = 0;

public:
    RegularMinHeap heap_;

    bool Reset(int grid_cells) {
        if (grid_cells < 0) return false;
        try {
            if (nodes_.empty()) nodes_.resize(RegularMinHeap::MaxNodes);
            heap_.Clear();
            blocked_height_.resize(static_cast<std::size_t>(grid_cells));
            blocked_stamp_.resize(static_cast<std::size_t>(grid_cells));
        } catch (...) {
            return false;
        }
        active_nodes_ = 0;
        if (++stamp_ == 0) {
            std::fill(blocked_stamp_.begin(), blocked_stamp_.end(), 0u);
            stamp_ = 1;
        }
        return true;
    }

    int AllocNode(const RegularPathNode &node = {}) {
        if (active_nodes_ >= static_cast<int>(nodes_.size())) return -1;
        nodes_[active_nodes_] = node;
        return active_nodes_++;
    }

    int AllocNode(std::uint32_t cell_slot, int parent, int cell_height, int path_len,
                  float move_cost, float score, std::uint8_t step_face) {
        return AllocNode({cell_slot, parent, cell_height, path_len, move_cost, score, step_face});
    }

    RegularPathNode &Node(int idx) { return nodes_[idx]; }
    const RegularPathNode &Node(int idx) const { return nodes_[idx]; }
    RegularMinHeap &Heap() { return heap_; }

    bool IsFlatBlocked(int idx, int height) const {
        return static_cast<std::size_t>(idx) < blocked_stamp_.size()
            && blocked_stamp_[idx] == stamp_ && blocked_height_[idx] == height;
    }

    void MarkFlatBlocked(int idx, int height) {
        if (static_cast<std::size_t>(idx) >= blocked_stamp_.size() || height < INT16_MIN || height > INT16_MAX) return;
        blocked_stamp_[idx] = stamp_;
        blocked_height_[idx] = static_cast<std::int16_t>(height);
    }
};

	static constexpr short AdjacentCellDx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
	static constexpr short AdjacentCellDy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };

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
				reinterpret_cast<void (__thiscall*)(Address, Address)>(0x0042ACF0)(astar, foot);
		}
	};

	static thread_local RegularPathScratch g_RegularScratch;

DEFINE_HOOK(0x429A90, AStarClass_FindPathRegular_Fast, 0x7) {
    const Address astar = R->ECX();
    if (!astar || !R->ESP()) return 0;
    const Address from_ptr = Read<Address>(R->ESP(), 4);
    const Address to_ptr = Read<Address>(R->ESP(), 8);
    const Address foot = Read<Address>(R->ESP(), 12);
    auto *const moves = Read<int *>(R->ESP(), 16);
    int max_loops = Read<int>(R->ESP(), 20);
    bool const with_hs = Read<unsigned char>(R->ESP(), 24) != 0;
    if (!from_ptr || !to_ptr || !foot || !moves) return 0;

    auto const *map_array = Read<const Address *>(0x0087F924);
    int const stride = Read<int>(0x0089C2DC);
    Address const cell_subzones = Read<Address>(0x0087F858);
    int const cell_zone_count = Read<int>(0x0087F854);
    int const play_w = Read<int>(0x0087F8DC);
    int const play_h = Read<int>(0x0087F8E0);
    if (!map_array || Read<int>(0x0087F928) < 0x40000 || stride <= 0 || stride > 1024
        || !cell_subzones || cell_zone_count <= 0 || unsigned(cell_zone_count) > (UINTPTR_MAX - cell_subzones) / 10u
        || play_w <= 0 || play_w > 512 || play_h <= 0 || play_h > 512) return 0;

    auto const in_map = [](CellWord w) {
        return static_cast<unsigned>(w.x) < 512u && static_cast<unsigned>(w.y) < 512u;
    };
    auto const from_w = Read<CellWord>(from_ptr);
    auto const to_w = Read<CellWord>(to_ptr);
    if (!in_map(from_w) || !in_map(to_w)) return 0;
    auto const *from_slot = &map_array[(from_w.y << 9) + from_w.x];
    auto const *to_slot = &map_array[(to_w.y << 9) + to_w.x];
    Address const from_cell = *from_slot, to_cell = *to_slot;
    auto const no_path = [&] {
        R->EAX(0);
        return 0x0042A43Bu;
    };
    if (!from_cell || !to_cell) return no_path();
    if (from_w.x >= stride || from_w.y >= stride || to_w.x >= stride || to_w.y >= stride) return 0;

    if (!Read<Address>(foot)) return 0;
    auto const query_rtti = Method<QueryInt>(foot, 0x2C);
    auto const query_type = Method<QueryType>(foot, 0x84);
    if (!query_rtti || !query_type) return 0;
    int const rtti = query_rtti(foot);
    Address const ttype = query_type(foot);
    if (!ttype || Read<unsigned char>(ttype, 0xC94) != 0) return 0;

    int const dest_height = int(Read<signed char>(to_cell, 0x11B))
        + ((rtti == 2 || !(Read<std::uint32_t>(to_cell, 0x140) & 0x100u)) ? 0 : 4);
    int const start_height = int(Read<signed char>(from_cell, 0x11B));
    int cur_height = start_height + ((rtti == 2 || !Read<unsigned char>(foot, 0x8C)) ? 0 : 4);
    Write<int>(astar, dest_height, 0x34);
    Write<int>(astar, cur_height, 0x30);
    Write<int>(astar, Read<int>(ttype, 0x67C), 0x2C);
    Write<int>(astar, 0, 0x6C);
    Write<CellWord>(astar, from_w, 0x70);
    if (from_w.x == to_w.x && from_w.y == to_w.y && cur_height == dest_height) return no_path();

    auto *const reg_vis = Read<int *>(astar, 0x18);
    auto *const br_vis = Read<int *>(astar, 0x1C);
    auto *const br_cost = Read<float *>(astar, 0x20);
    auto *const reg_cost = Read<float *>(astar, 0x24);
    int const unique_id = Read<int>(astar, 0x28);
    auto const *fine_final_ids = Read<const int *>(astar, 0x40);
    int const fine_count = with_hs ? Read<int>(0x0087F85C) : 0;
    int const avoidance = Read<int>(astar, 0x3C);
    float const move_mul = Read<float>(astar, 0x04);
    bool const use_loco = Read<unsigned char>(astar, 0x08) != 0;
    if (!reg_vis || !br_vis || !br_cost || !reg_cost || (with_hs && (!fine_final_ids || fine_count <= 0))) return 0;
    int const grid_cells = stride * stride;
    if (grid_cells <= 0 || grid_cells > 1048576) return 0;

    using CanEnterCellFn = int (__thiscall *)(Address, Address, int, int, Address, bool);
    using GetMoveCostFn = double (__thiscall *)(Address, Address, Address, bool, int, Address);
    auto const can_enter_fn = Method<CanEnterCellFn>(foot, 0x1AC);
    auto const get_cost_fn = reinterpret_cast<GetMoveCostFn>(0x00429830);
    if (!can_enter_fn) return 0;

    AvoidanceGuard guard(astar, foot, avoidance);
    if (!g_RegularScratch.Reset(grid_cells)) return 0;
    static thread_local RetailFastSqrtLut g_RegularSqrtLut;
    auto const *sqrt_table = reinterpret_cast<const std::uint32_t *>(0x008650BCu);
    int const dx0 = from_w.x - to_w.x, dy0 = from_w.y - to_w.y;
    if (g_RegularScratch.AllocNode(reinterpret_cast<Address>(from_slot), -1, cur_height, 1, 0.0f,
                                   g_RegularSqrtLut.Lookup(dx0 * dx0 + dy0 * dy0, sqrt_table), 0) < 0) return 0;
    int const start_idx = from_w.x + stride * from_w.y;
    if (cur_height > start_height) {
        br_vis[start_idx] = unique_id;
        br_cost[start_idx] = 0.0f;
    } else {
        reg_vis[start_idx] = unique_id;
        reg_cost[start_idx] = 0.0f;
    }

    Address const unit_type = rtti == 1 ? Read<Address>(foot, 0x6C4) : 0;
    bool const is_passive = unit_type && Read<unsigned char>(unit_type, 0xE0C) != 0;
    if (max_loops < 0) max_loops = 0xFFF7;
    auto const facing_offsets = Read<std::array<int, 8>>(0x0089A304);
    int const zone_stride = play_w + play_h + 1;
    auto const *tubes = Read<const Address *>(0x008B413C);
    auto const *hier_path0 = reinterpret_cast<const std::uint16_t *>(astar + 0xBCu);
    static constexpr int offsets[8] = {-512, -511, 1, 513, 512, 511, -1, -513};
    static constexpr float facing_costs[8] = {0.001f, 0.005f, 0.002f, 0.006f, 0.003f, 0.007f, 0.004f, 0.008f};

    int tries = 0;
    int working_idx = 0;
    while (working_idx >= 0 && tries < max_loops) {
        auto const &working = g_RegularScratch.Node(working_idx);
        if (working.cell_slot == reinterpret_cast<Address>(to_slot) && working.cell_height == dest_height) break;
        auto const *working_from = reinterpret_cast<const Address *>(working.cell_slot);
        Address const cur_cell = working_from[0];
        if (!cur_cell) return no_path();
        auto const cur_w = Read<CellWord>(cur_cell, 0x24);
        int const from_idx = cur_w.x + stride * cur_w.y;
        int const from_height = int(Read<signed char>(cur_cell, 0x11B));
        bool const from_under_bridge = (Read<std::uint32_t>(cur_cell, 0x140) & 0x100u) != 0;
        short const from_tube = Read<short>(cur_cell, 0x116);
        int const face_limit = (from_tube >= 0 && tubes) ? 9 : 8;
        int temp_idx = -1;
        float temp_score = 0.0f;
        for (int face = 0; face < face_limit; ++face) {
            const Address *neighbor_slot;
            if (face < 8) {
                if (static_cast<unsigned>(cur_w.x + AdjacentCellDx[face]) >= 512u
                    || static_cast<unsigned>(cur_w.y + AdjacentCellDy[face]) >= 512u) continue;
                neighbor_slot = working_from + offsets[face];
            } else {
                Address const tube_obj = tubes[from_tube];
                if (!tube_obj) continue;
                auto const exit_w = Read<CellWord>(tube_obj, 0x28);
                if (!in_map(exit_w)) continue;
                neighbor_slot = &map_array[(exit_w.y << 9) + exit_w.x];
            }
            Address const ncell = *neighbor_slot;
            if (!ncell) continue;
            auto const nw = Read<CellWord>(ncell, 0x24);
            if (!in_map(nw)) continue;
            int const node_idx = face < 8 ? from_idx + facing_offsets[face] : nw.x + stride * nw.y;
            if (static_cast<unsigned>(node_idx) >= static_cast<unsigned>(grid_cells)) continue;
            std::uint32_t const nflags = Read<std::uint32_t>(ncell, 0x140);
            int const nheight = int(Read<signed char>(ncell, 0x11B));
            bool const base_level = !(nflags & 0x100u) || std::abs(cur_height - nheight) <= 1;
            bool const is_dest_slot = neighbor_slot == to_slot;
            int *const vis_arr = base_level ? reg_vis : br_vis;
            // Only the destination can end the search on a repeat visit.
            if (!is_dest_slot && vis_arr[node_idx] == unique_id) continue;

            int const zone_idx = std::clamp(nw.y * zone_stride + nw.x, 0, cell_zone_count - 1);
            int const subzone_id = int(Read<std::int16_t>(cell_subzones, static_cast<unsigned>(zone_idx) * 10u));
            if (with_hs && base_level
                && (subzone_id < 0 || subzone_id >= fine_count || fine_final_ids[subzone_id] != unique_id)
                && Read<unsigned char>(ncell, 0x122) == 0) continue;
            float *const cost_arr = base_level ? reg_cost : br_cost;
            if (vis_arr[node_idx] == unique_id && working.move_cost + 1.009 > double(cost_arr[node_idx])) continue;

            bool const flat_ground = !from_under_bridge && !(nflags & 0x100u) && from_tube < 0
                && Read<short>(ncell, 0x116) < 0 && cur_height == from_height && cur_height == nheight
                && !is_dest_slot && face < 8;
            if (flat_ground && g_RegularScratch.IsFlatBlocked(node_idx, cur_height)) continue;
            int const move = can_enter_fn(foot, ncell, face, cur_height, cur_cell, use_loco);
            if (move >= 7) {
                if (flat_ground) g_RegularScratch.MarkFlatBlocked(node_idx, cur_height);
                else if (is_dest_slot && !is_passive && std::abs(cur_height - dest_height) <= 1) goto breakout;
                continue;
            }
            if (vis_arr[node_idx] == unique_id) continue;

            float step_cost;
            if (face == 8) {
                step_cost = float(std::max(std::abs(cur_w.x - nw.x), std::abs(cur_w.y - nw.y)));
            } else if (move == 0 && base_level && !(nflags & 0x40000u)) {
                step_cost = move_mul + facing_costs[face];
            } else {
                step_cost = float(get_cost_fn(astar, working.cell_slot, reinterpret_cast<Address>(neighbor_slot),
                                              !base_level, move, foot)) * move_mul + facing_costs[face];
            }
            int new_height = nheight;
            if ((nflags & 0x100u) && ((from_under_bridge && working.cell_height == from_height + 4)
                || (!from_under_bridge && std::abs((nheight - working.cell_height) + 3) <= 1))) new_height += 4;

            float const new_move_cost = working.move_cost + step_cost;
            int const dx = nw.x - to_w.x, dy = nw.y - to_w.y;
            float const new_score = new_move_cost + g_RegularSqrtLut.Lookup(dx * dx + dy * dy, sqrt_table);
            int const new_idx = g_RegularScratch.AllocNode(reinterpret_cast<Address>(neighbor_slot), working_idx,
                new_height, working.path_len + 1, new_move_cost, new_score, static_cast<std::uint8_t>(face));
            if (new_idx < 0) return no_path();

            // Hold the lowest scoring neighbor for the next heap replacement.
            if (temp_idx < 0 || new_score < temp_score) {
                if (temp_idx >= 0) g_RegularScratch.Heap().Push(temp_score, static_cast<std::uint32_t>(temp_idx));
                temp_idx = new_idx;
                temp_score = new_score;
            } else {
                g_RegularScratch.Heap().Push(new_score, static_cast<std::uint32_t>(new_idx));
            }
            vis_arr[node_idx] = unique_id;
            cost_arr[node_idx] = new_move_cost;
            int const hidx = Read<int>(astar, 0x6C);
            if (hidx >= 0 && hidx < 499 && subzone_id == int(hier_path0[hidx + 1])) {
                Write<int>(astar, hidx + 1, 0x6C);
                Write<CellWord>(astar, nw, 0x70);
            }
        }
        working_idx = g_RegularScratch.Heap().ReplaceOrPop(temp_idx, temp_score);
        if (working_idx >= 0) {
            cur_height = g_RegularScratch.Node(working_idx).cell_height;
            Write<int>(astar, cur_height, 0x30);
        }
        ++tries;
    }

breakout:
    if (tries == 10000 || working_idx < 0 || tries == max_loops
        || g_RegularScratch.Node(working_idx).path_len < 2) return no_path();

    auto const &fin = g_RegularScratch.Node(working_idx);
    int const plen = fin.path_len;
    int cost_i = static_cast<int>(fin.score);
    if (cost_i == 0) cost_i = 1;
    constexpr Address path = 0x0089A2D8u;
    constexpr Address heights = 0x0089A324u;
    Write<int>(path, cost_i, 4);
    Write<int>(path, plen, 8);
    Write<Address>(path, reinterpret_cast<Address>(moves), 12);
    Write<Address>(path, 0, 16);
    Write<Address>(path, heights, 20);
    Write<CellWord>(path, CellWord{0, 0}, 24);

    auto *cell_heights = reinterpret_cast<std::uint32_t *>(heights);
    int cur_i = working_idx;
    for (int i = plen - 2; i >= 0; --i) {
        auto const &cn = g_RegularScratch.Node(cur_i);
        int const p_i = cn.parent;
        if (p_i >= 0) {
            if (i < 2000) cell_heights[i] = static_cast<std::uint32_t>(g_RegularScratch.Node(p_i).cell_height);
            moves[i] = static_cast<int>(cn.step_face);
        }
        cur_i = p_i;
        if (cur_i < 0) break;
    }
    moves[plen - 1] = -1;
    Write<CellWord>(path, from_w, 0);
    using PathPass = void (__thiscall *)(Address, Address, Address);
    reinterpret_cast<PathPass>(0x0042B210)(astar, path, foot);
    reinterpret_cast<PathPass>(0x0042B7F0)(astar, path, foot);
    R->EAX(path);
    return 0x0042A43Bu;
}

	struct HierHeapItem
	{
		float score;
		std::uint32_t node_idx;
	};

	class HierMinHeap
	{
		std::array<HierHeapItem, 10001> items_{};
		unsigned size_ = 0;

	public:
		void Clear() { size_ = 0; }
		bool Empty() const { return size_ == 0; }

		void Push(float score, std::uint32_t idx)
		{
			if (size_ == items_.size())
				return;

			unsigned pos = size_++;

			while (pos)
			{
				const unsigned parent = (pos - 1) / 2;

				if (!(score < items_[parent].score))
					break;

				items_[pos] = items_[parent];
				pos = parent;
			}

			items_[pos] = { score, idx };
		}

		HierHeapItem Pop()
		{
			if (Empty())
				return {};

			const auto top = items_[0];
			const auto tail = items_[--size_];
			unsigned pos = 0;

			while (pos * 2 + 1 < size_)
			{
				unsigned child = pos * 2 + 1;

				if (child + 1 < size_ && items_[child + 1].score < items_[child].score)
					++child;

				if (!(items_[child].score < tail.score))
					break;

				items_[pos] = items_[child];
				pos = child;
			}

			items_[pos] = tail;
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
			int level_count = 0;
			int start = -1;
			int end = -1;
			int mzone = -1;
			int count = 0;
			bool ok = false;
			std::array<std::uint16_t, 500> path{};
		};

		void Sync(std::uint64_t epoch, int frame)
		{
			if (frame < last_frame_)
				++local_epoch_;

			last_frame_ = frame;
			const auto key_epoch = KeyEpoch(epoch);

			if (key_epoch != current_epoch_)
			{
				current_epoch_ = key_epoch;
				next_.fill(0);
			}
		}

		const Entry* Find(int level, std::uint64_t epoch, int level_count, int start, int end, int mzone) const
		{
			if (static_cast<unsigned>(level) >= levels_.size() || levels_[level].empty())
				return nullptr;

			const auto key_epoch = KeyEpoch(epoch);

			if (key_epoch != current_epoch_)
				return nullptr;

			const unsigned index = Index(start, end, mzone);

			for (unsigned probe = 0; probe < 2; ++probe)
			{
				const auto& slot = levels_[level][(index + probe) & (Slots - 1u)];

				if (slot.epoch == key_epoch && slot.level_count == level_count
					&& slot.start == start && slot.end == end && slot.mzone == mzone)
				{
					return &slot;
				}
			}

			return nullptr;
		}

		void Store(int level, std::uint64_t epoch, int level_count, int start, int end, int mzone,
			bool ok, const std::uint16_t* path, int count)
		{
			if (static_cast<unsigned>(level) >= levels_.size() || level_count <= 0
				|| (ok && (!path || count <= 0 || count > 500)))
			{
				return;
			}

			Sync(epoch, last_frame_);
			auto& slots = levels_[level];

			if (slots.empty())
			{
				try
				{
					slots.resize(Slots);
				}
				catch (...)
				{
					return;
				}
			}

			const unsigned index = Index(start, end, mzone);
			Entry* target = nullptr;

			for (unsigned probe = 0; probe < 2; ++probe)
			{
				auto& slot = slots[(index + probe) & (Slots - 1u)];

				if (slot.start == start && slot.end == end && slot.mzone == mzone
					&& slot.level_count == level_count)
				{
					target = &slot;
					break;
				}

				if (!target && (slot.epoch != current_epoch_ || !slot.level_count))
					target = &slot;
			}

			if (!target)
			{
				target = &slots[(index + next_[level]) & (Slots - 1u)];
				next_[level] ^= 1u;
			}

			target->epoch = current_epoch_;
			target->level_count = level_count;
			target->start = start;
			target->end = end;
			target->mzone = mzone;
			target->ok = ok;
			target->count = ok ? count : 0;

			if (ok)
				std::copy_n(path, count, target->path.data());
		}

	private:
		std::array<std::vector<Entry>, 3> levels_;
		std::array<unsigned, 3> next_{};
		std::uint64_t local_epoch_ = 0;
		std::uint64_t current_epoch_ = 0;
		int last_frame_ = -1;

		std::uint64_t KeyEpoch(std::uint64_t epoch) const
		{
			return epoch ^ (local_epoch_ << 32);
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
		int entry_count;
		int bound;
		int* final_ids;
		int* working_ids;
		float* costs;
		Address track_vec;
	};

	struct HierNode
	{
		int parent;
		int subzone;
		float score;
		int depth;
	};

	static_assert(sizeof(HierNode) == 16);

	static thread_local HierMinHeap g_HierHeap;
	static thread_local HierPathCache g_HierCache;
	static std::atomic<std::uint64_t> g_MapTopologyEpoch{ 1 };

	int SearchHierLevel(const HierLevel& level, const HierLevel* coarser, int lvl, Address nodePool,
		int uniqueId, const int* passTable, Address house, double threatAvoidance)
	{
		static constexpr float passScore[8] = { 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f };
		using QueryThreat = int (__thiscall*)(Address, Address, int, int, int);
		auto& heap = g_HierHeap;
		heap.Clear();
		Write(nodePool, HierNode{ -1, level.start, 0.0f, 0 });
		int nodeCount = 1;
		level.working_ids[level.start] = uniqueId;
		level.costs[level.start] = 0.0f;
		heap.Push(0.0f, 0u);

		while (!heap.Empty())
		{
			const auto top = heap.Pop();
			const Address bestNode = nodePool + top.node_idx * sizeof(HierNode);
			const int fromSub = Read<int>(bestNode, 4);

			if (fromSub == level.end)
				return static_cast<int>(top.node_idx);

			if (top.score > level.costs[fromSub])
				continue;

			const int nextDepth = Read<int>(bestNode, 12) + 1;
			const Address fromTr = level.track_vec + static_cast<unsigned>(fromSub) * 36u;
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

				const Address toTr = level.track_vec + static_cast<unsigned>(toSub) * 36u;
				const int pass = Read<int>(toTr, 0x1C);

				if (static_cast<unsigned>(pass) >= 8u || passTable[pass] != 1)
					continue;

				if (coarser && pass != 1)
				{
					const int parentSub = Read<short>(toTr, 0x18);

					if (static_cast<unsigned>(parentSub) >= static_cast<unsigned>(coarser->entry_count)
						|| coarser->final_ids[parentSub] != uniqueId)
					{
						continue;
					}
				}

				int threat = 0;

				if (threatAvoidance > 0.00001)
				{
					threat = static_cast<int>(reinterpret_cast<QueryThreat>(0x00585F40)(
						0x0087F7E8, house, lvl, fromSub, toSub) * threatAvoidance);
				}

				const double extra = Read<unsigned char>(connection, 4) ? 0.001 : 0.0;
				const float score = static_cast<float>(passScore[pass] + top.score + double(threat) + extra);

				if (level.working_ids[toSub] != uniqueId || level.costs[toSub] > score)
				{
					if (nodeCount >= 10000)
						break;

					Write(nodePool + nodeCount * sizeof(HierNode),
						HierNode{ static_cast<int>(top.node_idx), toSub, score, nextDepth });
					heap.Push(score, static_cast<std::uint32_t>(nodeCount));
					level.working_ids[toSub] = uniqueId;
					level.costs[toSub] = score;
					++nodeCount;
				}
			}
		}

		return -1;
	}

	DEFINE_HOOK(0x42C1C0, AStarClass_Reset_HierCacheEpoch, 0x8)
	{
		g_MapTopologyEpoch.fetch_add(1, std::memory_order_relaxed);
		return 0;
	}

	DEFINE_HOOK(0x584E50, SubzoneClass_Unreg_HierCacheEpoch, 0x7)
	{
		g_MapTopologyEpoch.fetch_add(1, std::memory_order_relaxed);
		return 0;
	}

	DEFINE_HOOK(0x5851B0, SubzoneClass_Reg_HierCacheEpoch, 0x7)
	{
		g_MapTopologyEpoch.fetch_add(1, std::memory_order_relaxed);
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
			threatAvoidance = reinterpret_cast<double (__thiscall*)(Address)>(0x004DC760)(foot);
			house = Read<Address>(foot, 0x21C);
		}

		const bool avoidThreats = threatAvoidance > 0.00001;
		const Address cellSubzones = Read<Address>(0x0087F858);
		const Address nodePool = Read<Address>(astar, 0x64);
		const int uniqueId = Read<int>(astar, 0x28);

		if (!cellSubzones || !nodePool)
			return 0;

		using CellIndex = int (__thiscall*)(Address, Address);
		const auto cellIndex = reinterpret_cast<CellIndex>(0x0056D3F0);
		const int fromIdx = cellIndex(0x0087F7E8, fromPtr);
		const int toIdx = cellIndex(0x0087F7E8, toPtr);

		if (fromIdx < 0 || toIdx < 0)
			return 0;

		HierLevel levels[3];

		for (unsigned lvl = 0; lvl < 3; ++lvl)
		{
			auto& level = levels[lvl];
			level.start = Read<std::int16_t>(cellSubzones, fromIdx * 10u + lvl * 2u);
			level.end = Read<std::int16_t>(cellSubzones, toIdx * 10u + lvl * 2u);
			level.final_ids = Read<int*>(astar, 0x40u + lvl * 4u);
			level.working_ids = Read<int*>(astar, 0x4Cu + lvl * 4u);
			level.costs = Read<float*>(astar, 0x58u + lvl * 4u);
			level.track_vec = Read<Address>(0x0087F878u + lvl * 24u);
			const int trackCount = Read<int>(0x0087F884u + lvl * 24u);
			level.entry_count = Read<int>(0x0087F85Cu + lvl * 4u);
			level.bound = std::min(trackCount, level.entry_count);

			if (!level.final_ids || !level.working_ids || !level.costs || !level.track_vec
				|| level.start < 0 || level.start >= level.bound
				|| level.end < 0 || level.end >= level.bound)
			{
				return 0;
			}
		}

		const auto epoch = g_MapTopologyEpoch.load(std::memory_order_relaxed);
		g_HierCache.Sync(epoch, Read<int>(0x00A8ED84));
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
			auto* finalIds = level.final_ids;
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
				if (const auto* hit = g_HierCache.Find(lvl, epoch, bound, sSub, eSub, mzone))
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
					g_HierCache.Store(lvl, epoch, bound, sSub, eSub, mzone, false, nullptr, 0);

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
				g_HierCache.Store(lvl, epoch, bound, sSub, eSub, mzone, true, outPath, pathCount);
		}

		return finish(true);
	}
}
