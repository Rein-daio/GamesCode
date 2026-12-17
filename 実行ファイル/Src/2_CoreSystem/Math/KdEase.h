#pragma once
//Easing=0-1の値に緩急をつける計算式
class KdEase 
{
public:
	enum EaseType
	{
		Linear,//線形補間(イージング無し)
		InQuad,//徐々に早く
		OutQuad,//最初早く終盤遅く(一番使う)
		OutBack,//スピードを出して通り過ぎてから戻る
		OutWeeb,//波紋
		OutFast,//最初遅く終盤急加速
	};
    static float Ease(EaseType type, float val)
    {
        val = std::clamp(val, 0.0f, 1.0f);

        switch (type)
        {
        case EaseType::Linear:
            return val;

        case EaseType::InQuad:
            return val * val;

        case EaseType::OutQuad:
            return 1.0f - (1.0f - val) * (1.0f - val);

        case EaseType::OutBack:
        {
            const float c1 = 1.70158f;
            const float c3 = c1 + 1.0f;
            return 1.0f + c3 * std::pow(val - 1.0f, 3.0f)
                + c1 * std::pow(val - 1.0f, 2.0f);
        }
        // ★ 波紋（Weeb）
        case EaseType::OutWeeb:
        {
            // 波の回数
            const float waveCount = 5.0f;

            // 0 → 1 で振幅が増え、1 → 0 で減衰
            float amp = val * (0.5f - val);  // ← これが開始位置に戻るポイント
            if (amp<0)
            {
                amp *= -1;
            }
            // 波形
            float wave = std::sin(val * waveCount * 3.14159265f);

            // 強さ
            const float strength = 1.0f; // 調整可能

            return val + wave * amp * strength;
        }


        // ★ 終盤急加速（OutFast）
        case EaseType::OutFast:
        {
            return 1.0f - std::pow(2.0f, -10.0f * val);
        }
        default:
            return val;
        }
    }

	
	

private:
	KdEase() = delete;
	~KdEase() = delete;

};

