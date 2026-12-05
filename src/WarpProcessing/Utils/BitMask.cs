using System;

namespace Warp9.Utils
{
    public static class BitMask
    {
        public static int GetArraySize(int numBits)
        {
            return (numBits + 31) / 32;
        }

        public static int[] MakeBitMask(ReadOnlySpan<bool> data, int repeat = 1)
        {
            int len = GetArraySize(data.Length * repeat);
            int[] ret = new int[len];

            MakeBitMask(ret.AsSpan(), data, repeat);

            return ret;
        }

        public static int[] MakeBitMask(ReadOnlySpan<float> data, float thresh, int repeat = 1)
        {
            int n = data.Length;
            bool[] allow = new bool[n];

            for (int i = 0; i < n; i++)
                allow[i] = data[i] > thresh;

            int len = GetArraySize(data.Length * repeat);
            int[] ret = new int[len];

            MakeBitMask(ret.AsSpan(), allow, repeat);

            return ret;
        }

        public static T[] Expand<T>(ReadOnlySpan<int> packedData, int numBits, T zeroValue, T oneValue) where T : struct
        {
            T[] ret = new T[numBits];

            for (int i = 0; i < numBits; i++)
            {
                if (((packedData[i >> 5] >> (i & 0x1f)) & 0x1) == 1)
                    ret[i] = oneValue;
                else
                    ret[i] = zeroValue;
            }

            return ret;
        }

        public static int MakeBitMask(Span<int> mask, ReadOnlySpan<bool> data, int repeat = 1)
        {
            int ret = 0;

            if (repeat < 1 || repeat > 32)
                throw new ArgumentOutOfRangeException();

            ulong accum = 0;
            ulong one = (1UL << repeat) - 1;
            int n = data.Length;
            int cached = 0;
            int ptr = 0;

            for (int i = 0; i < n; i++)
            {
                if (data[i])
                {
                    accum |= one << cached;
                    ret++;
                }

                cached += repeat;

                if (cached >= 32)
                {
                    mask[ptr] = (int)(accum & 0xffffffff);
                    accum >>= 32;
                    cached -= 32;
                    ptr++;
                }
            }

            if(cached != 0)
                mask[ptr] = (int)(accum & 0xffffffff);

            return ret; 
        }
    }
}
