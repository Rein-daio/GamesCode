#include "KdVoxelDebrisComponent.h"
#include "KdModelRendererComponent.h"
#include "1_Framework/KdPerfProbe.h"

SetClassAssembly(KdVoxelDebrisComponent, "Component");

void KdVoxelDebrisComponent::Setup(const KdVector3& velocity, const KdVector3& angularVelocity, float radius, float lifeTime,
	std::function<float(float, float)> groundFunc)
{
	m_velocity = velocity;
	m_angularVelocity = angularVelocity;
	m_radius = std::max(radius, 0.01f);
	m_life = std::max(lifeTime, 0.1f);
	m_groundFunc = std::move(groundFunc);
	m_age = 0.0f;
	m_resting = false;
	m_stateReady = false;  // 位置・回転は最初の Update で取り込み直す（生成側が Setup 後に配置するため）
	m_groundValid = false;

	if (!m_active)
	{
		m_active = true;
		++s_liveCount;
	}
}

void KdVoxelDebrisComponent::Deactivate()
{
	if (!m_active) return;
	m_active = false;
	--s_liveCount;
}

// 終了：Destroy せずプールへ戻す
void KdVoxelDebrisComponent::Recycle()
{
	Deactivate();
	m_groundFunc = nullptr;

	auto owner = GetGameObject();
	if (!owner) return;

	owner->SetEnable(false);

	// プールが上限なら、これ以上溜めずに破棄する（破片オブジェクトが増え続けるのを防ぐ）
	if (s_poolMax > 0 && (int)s_pool.size() >= s_poolMax)
	{
		s_pool.erase(std::remove_if(s_pool.begin(), s_pool.end(),
			[](const std::weak_ptr<KdGameObject>& w) { return w.expired(); }), s_pool.end());

		if ((int)s_pool.size() >= s_poolMax)
		{
			owner->Destroy();
			return;
		}
	}
	s_pool.push_back(owner);
}

// プールへ補充する
void KdVoxelDebrisComponent::PrewarmPool(int targetCount, int maxPerCall)
{
	s_poolMax = targetCount;
	if ((int)s_pool.size() >= targetCount) return;

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;
	auto root = scene->GetRootObject();
	if (!root) return;

	// 無効になったもの（シーン破棄など）を取り除く
	s_pool.erase(std::remove_if(s_pool.begin(), s_pool.end(),
		[](const std::weak_ptr<KdGameObject>& w) { return w.expired(); }), s_pool.end());

	for (int i = 0; i < maxPerCall && (int)s_pool.size() < targetCount; ++i)
	{
		auto obj = std::make_shared<KdGameObject>();
		obj->Initialize("VoxelDebris");
		obj->SetSerializable(false);
		obj->AddComponent<KdModelRendererComponent>();
		obj->AddComponent<KdVoxelDebrisComponent>();
		obj->SetParent(root, true);
		obj->SetEnable(false); // 待機中
		s_pool.push_back(obj);
	}
}

std::shared_ptr<KdGameObject> KdVoxelDebrisComponent::AcquireFromPool()
{
	while (!s_pool.empty())
	{
		auto obj = s_pool.back().lock();
		s_pool.pop_back();
		if (obj) return obj;
	}
	return nullptr;
}

void KdVoxelDebrisComponent::Update()
{
	// ※ 破片は大量にあるため、ここでは KD_PERF（計測）を使わない。計測自体が破片数ぶん重くなる
	//   （コンポーネント単位の計測は呼び出し側で行われる）
	auto owner = GetGameObject();
	if (!owner) return;
	auto trans = owner->GetTransform();
	if (!trans) return;

	const float dt = std::min(KdTime::GetInstance().GetDeltaTime(), 0.05f); // ヒッチ時に地面を突き抜けないよう丸める

	//-------------------------------------------------
	// 寿命
	//-------------------------------------------------
	m_age += dt;
	if (m_age >= m_life)
	{
		Recycle();
		return;
	}

	//-------------------------------------------------
	// 初回だけ Transform から位置・回転を取り込む（以降は自前の値を更新して書き戻すだけ）
	//-------------------------------------------------
	if (!m_stateReady)
	{
		m_pos = trans->GetPosition();
		m_rot = trans->GetRotation();

		// 親が無い／親を無視／親が単位行列なら、ワールド値＝ローカル値として直接書ける
		bool identityParent = trans->IsIgnoreParent();
		if (!identityParent)
		{
			auto parent = owner->GetParent();
			identityParent = (parent == nullptr) ||
				(parent->GetTransform() && parent->GetTransform()->GetWorldMatrix() == KdMatrix::Identity);
		}
		m_localSpace = identityParent;
		m_stateReady = true;
	}

	const float remain = m_life - m_age;
	if (remain < m_shrinkTime)
	{
		const float s = std::max(remain / m_shrinkTime, 0.0f);
		if (m_localSpace) trans->SetLocalScale(KdVector3(s, s, s));
		else              trans->SetScale(KdVector3(s, s, s));
	}

	if (m_resting) return;

	//-------------------------------------------------
	// 運動
	//-------------------------------------------------
	m_velocity.y += m_gravity * dt;
	m_velocity = m_velocity * std::max(0.0f, 1.0f - m_airDrag * dt);

	KdVector3 pos = m_pos + m_velocity * dt;

	const float w = m_angularVelocity.Length();
	const bool rotated = (w > 1e-3f);
	if (rotated)
	{
		KdVector3 axis = m_angularVelocity / w;
		m_rot = m_rot * KdQuaternion::CreateFromAxisAngle(axis, w * dt);
		m_rot.Normalize();
	}

	//-------------------------------------------------
	// 地面
	//   地面の高さは「近くにいる時」か「水平に少し動いた時」だけ引き直す。
	//   高く舞い上がっている間は、前回の値を使い回して関数呼び出し（ハッシュ検索）を省く
	//-------------------------------------------------
	if (m_groundFunc)
	{
		const float dx = pos.x - m_groundX;
		const float dz = pos.z - m_groundZ;
		const float margin = std::max(m_radius * 2.0f, std::fabs(m_velocity.y) * dt * 2.0f);
		bool neard = pos.y < m_groundY + margin + m_radius;
		if (!m_groundValid || neard || (dx * dx + dz * dz) > 1.0f)
		{
			m_groundY = m_groundFunc(pos.x, pos.z);
			m_groundX = pos.x;
			m_groundZ = pos.z;
			m_groundValid = true;
		}

		const float restY = m_groundY + m_radius * 0.5f; // 破片の中心が地面からこの高さ
		if (pos.y < restY)
		{
			pos.y = restY;

			if (m_velocity.y < -1.5f)
			{
				// バウンド：水平は少し減速、回転も減衰
				m_velocity.y = -m_velocity.y * m_bounce;
				m_velocity.x *= 0.7f;
				m_velocity.z *= 0.7f;
				m_angularVelocity = m_angularVelocity * m_spinDamping;
			}
			else
			{
				// 転がり・停止
				m_velocity.y = 0.0f;
				const float k = std::max(0.0f, 1.0f - m_groundFriction * dt);
				m_velocity.x *= k;
				m_velocity.z *= k;
				m_angularVelocity = m_angularVelocity * k;

				if (m_velocity.LengthSquared() < 0.01f && m_angularVelocity.LengthSquared() < 0.05f)
				{
					m_resting = true;
				}
			}
		}
	}

	m_pos = pos;

	if (m_localSpace)
	{
		trans->SetLocalPosition(pos);
		if (rotated) trans->SetLocalRotation(m_rot);
	}
	else
	{
		trans->SetPosition(pos);
		if (rotated) trans->SetRotation(m_rot);
	}
}
