#pragma once

#include <memory>
#include <string>
#include <typeinfo>

#include "../../2_CoreSystem/ClassAssembly/KdClassAssembly.h"
#include "../../2_CoreSystem/Graphics/KdDirectX.h"
#include "../../2_CoreSystem/KdObject.h"
#include "../../2_CoreSystem/nlohmann/KdJsonUtility.h"

// Windows.hのGetClassNameマクロとの衝突回避
#ifdef GetClassName
#undef GetClassName
#endif

class KdGameObject;

//=====================================================
//
// KdComponent : 全コンポーネントの基底クラス
//
// GameObjectに「機能」を追加するための部品。
// KdGameObjectは複数のKdComponentを持つことができ、
// KdScene::Update()/LateUpdate()から、そのGameObjectが
// 持っている全KdComponentのUpdate()/LateUpdate()が呼ばれる。
//
//=====================================================
class KdComponent : public KdObject {
public:
  //===============================
  // 持ち主(GameObject)への参照
  //===============================

  // このコンポーネントの持ち主(GameObject)を設定する
  void SetGameObject(std::shared_ptr<KdGameObject> obj) {
    m_pGameObject = obj.get();
  }

  // 持ち主を shared_ptr で取得する
  std::shared_ptr<KdGameObject> GetGameObject() const;

  // 持ち主を生ポインタで取得する（shared_ptrの生成コストを避けたい時用）
  KdGameObject *GetGameObjectRaw() const { return m_pGameObject; }

  //===============================
  // 有効/無効
  //===============================

  // 有効フラグを設定する。
  // false にすると、このコンポーネントの Update()/LateUpdate() は
  // 呼ばれなくなる（各派生クラスのUpdate内で m_enable を見て早期returnする実装が多い）。
  void SetEnable(bool enable) { m_enable = enable; }
  bool IsEnable() const { return m_enable; }

  //===============================
  // ライフサイクル関数
  // （呼ばれるタイミングは KdScene::Update()/LateUpdate() を参照）
  //===============================

  // 生成直後（AddComponent時）に１度だけ実行される
  virtual void Awake() {}

  // 初回Updateの直前に１度だけ実行される
  // （TryStart()経由で、実際に必要になった時に遅延して呼ばれる）
  virtual void Start() {}
  // シーンの切り替えの直後１度だけ実行される
  virtual void ReStart() {}


  // 毎フレームの更新処理
  virtual void Update() {}

  // 1秒に1回程度の頻度でよい、重い処理用の更新関数
  // （KdScene::Update()側で呼び出し頻度が間引かれている）
  virtual void HeavyUpdate() {}

  // Update()の後に呼ばれる更新処理
  // （「他のオブジェクトのUpdateが全部終わった後に判定したい」処理に使う）
  virtual void LateUpdate() {}

  // Deserialize(読み込み)完了後、ツリー構築が終わってから呼ばれる
  // （他のGameObjectへの参照解決など、読み込み順序に依存する初期化はここで行う）
  virtual void PostDeserialize() {}

  // 描画準備処理（実際のDraw呼び出し前に必要なセットアップ用）
  virtual void PreDraw() {}

  // 描画処理
  virtual void Draw(int phaseID) {}

  // 初回のみ Start() を呼び出すためのラッパー。
  // KdScene::Update() から毎フレーム呼ばれるが、実際に Start() が
  // 実行されるのは最初の1回だけ。
  void TryStart() {
    if (m_isStarted == false) {
      m_isStarted = true;
      Start();
    }
  }
  

  //===============================
  // Serialize / Deserialize（保存・読み込み）
  //===============================

  // JSONデータから、このコンポーネントの内容を復元する。
  // 派生クラスでoverrideする場合は、基底クラス分の処理
  // （Guid・Enableの復元）を忘れずに呼ぶこと。
  virtual void Deserialize(const nlohmann::json &jsonData) {
    std::string strGuid;
    KdJsonUtility::GetValue(jsonData, "Guid", &strGuid);
    if (strGuid.empty() == false) {
      m_guid.FromString(strGuid);
    }
    if (jsonData.contains("Enable"))
    {
        m_enable = jsonData["Enable"].get<bool>();
    }
  }

  // このコンポーネントの内容をJSONデータへ変換する
  virtual void Serialize(nlohmann::json &outJson) const {
    outJson["ClassName"] = GetClassName();
    outJson["Guid"] = m_guid.ToString();
    outJson["Enable"] = m_enable;
  }

  // 固有ID(Guid)を取得する
  const KdGuid &GetGuid() const { return m_guid; }

  // 固有IDを新しく生成し直す（複製時などに使う）
  void GenerateNewGuid() { m_guid.NewGuid(); }

  //===============================
  // Editor
  //===============================
  virtual void Editor_ImGui();

  //===============================
  // その他
  //===============================
  void HideInspector() { m_hideInspector = true; }
  void ValidInspector() { m_hideInspector = false; }

  // 「初期化担当コンポーネント」かどうか。
  // KdScene::Update() が、GameObjectがまだ未初期化(IsInit()==false)の間、
  // このtrueを返すコンポーネントだけを先行してUpdateするために使われる。
  virtual bool IsInitComponent() const { return false; }

protected:
  // 固有ID
  KdGuid m_guid;

  // 有効/無効フラグ
  bool m_enable = true;

  // Start実行済みフラグ（TryStart()の多重実行防止用）
  bool m_isStarted = false;
  bool m_isReStarted = false;

  // どのライフサイクル関数がoverrideされているかを示すビットフラグ
  // （KdClassAssembly::Adaptor によって自動的に設定される。下記参照）
  unsigned int m_funcFlags = 0;

  // Inspector(エディタ上の詳細パネル)に非表示にするか
  bool m_hideInspector = false;

public:
  // m_funcFlags で使うビットフラグの定義
  enum {
    FuncFlag_Awake = 1 << 0,
    FuncFlag_Start = 1 << 1,
    FuncFlag_Update = 1 << 2,
    FuncFlag_LateUpdate = 1 << 3,
    FuncFlag_PreDraw = 1 << 4,
    FuncFlag_PostDeserialize = 1 << 5,
  };
  void SetFuncFlag(unsigned int flag) { m_funcFlags |= flag; }
  bool CheckFuncFlag(unsigned int flag) const {
    return (m_funcFlags & flag) != 0;
  }

private:
  // 持ち主(GameObject)への生ポインタ。
  // shared_ptrにしないのは、GameObject→Component→GameObject の
  // 循環参照を避けるため（所有権はGameObject側の m_components が持つ）。
  KdGameObject *m_pGameObject = nullptr;
};

//=====================================================================
// KdClassAssembly::Adaptor のKdComponent向け特殊化
//
// クラスがKdComponentを継承している場合、そのクラスが
// Awake/Start/Update等をoverrideしているかどうかを、
// テンプレートを使ってコンパイル時に判定し、m_funcFlags に反映する。
//
// これにより、実行時に「このコンポーネントはUpdate()を実装しているか」を
// 仮想関数呼び出し無しに（フラグの読み取りだけで）判定できるようになり、
// 空のUpdate()を大量に呼び出すコストを避けられる……という設計だが、
// 現状の KdScene::Update() はこのフラグを直接は使わず、常に
// comp->Update() を呼び出している点に注意（フラグは他の用途で使われる想定）。
//=====================================================================
template <class T>
struct KdClassAssembly::Adaptor<
    T, std::enable_if_t<std::is_base_of_v<KdComponent, T>>> {
  static void Check(KdClassAssembly::Node &node) {
    if (&T::Awake != &KdComponent::Awake) {
      node.FuncFlags |= KdComponent::FuncFlag_Awake;
    }
    if (&T::Start != &KdComponent::Start) {
      node.FuncFlags |= KdComponent::FuncFlag_Start;
    }
    if (&T::Update != &KdComponent::Update) {
      node.FuncFlags |= KdComponent::FuncFlag_Update;
    }
    if (&T::LateUpdate != &KdComponent::LateUpdate) {
      node.FuncFlags |= KdComponent::FuncFlag_LateUpdate;
    }
    if (&T::PreDraw != &KdComponent::PreDraw) {
      node.FuncFlags |= KdComponent::FuncFlag_PreDraw;
    }
    if (&T::PostDeserialize != &KdComponent::PostDeserialize) {
      node.FuncFlags |= KdComponent::FuncFlag_PostDeserialize;
    }
  }

  static void Setup(const std::shared_ptr<T> &instance,
                    const KdClassAssembly::Node &node) {
    instance->SetFuncFlag(node.FuncFlags);
  }
};

// 描画が必要なコンポーネントの基底クラス
class KdRendererComponent : public KdComponent {
public:
  virtual void Draw(bool opaque, KdShader::PassTags passTag) {}
};
