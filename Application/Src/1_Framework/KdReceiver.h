#pragma once

class KdGameObject;

// 通知される内容
struct NoticeInfo
{
	std::string Type = "";
	std::shared_ptr<KdGameObject> notifier = nullptr;
	KdVector3 hitPos = {};

	// その他汎用データ
	nlohmann::json extraDatas;
};

// 通知を受け取りたいスクリプトコンポーネントが継承する
class IKdReceiver
{
public:
	~IKdReceiver(){}

	virtual void OnNotify(const NoticeInfo& info) = 0;
};