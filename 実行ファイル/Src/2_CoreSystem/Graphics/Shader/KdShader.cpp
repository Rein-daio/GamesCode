#include "KdShader.h"

// インクルードファイルの検索パスを取得
static std::filesystem::path GetSystemIncludePath()
{
	if (std::filesystem::exists("Src/2_CoreSystem/Graphics/Shader"))
	{
		return "Src/2_CoreSystem/Graphics/Shader";
	}
	return "Assets/System/Shader";
}

// file1とfile2の更新日時をチェックし、file1の方が新しい場合はtrue
static bool CompareFileTime(const std::filesystem::path& file1, const std::filesystem::path& file2)
{
	std::filesystem::file_time_type time1 = std::filesystem::last_write_time(file1);
	std::filesystem::file_time_type time2 = std::filesystem::last_write_time(file2);

	if (time1 > time2)return true;

	return false;
}

//========================================================
// 
// HLSLソース解析時の#includeを解決するためのクラス
// 
//========================================================
class ShaderIncludeClass : public ID3DInclude
{
public:
	// インクルードファイルのディレクトリリスト
	// #includeは、ここに登録されているフォルダで検索されるようにするため、事前にパスを入れておくこと
	std::vector<std::filesystem::path> m_dirs;

	// 解析後、インクルードしたヘッダーファイルのパスリスト
	std::vector<std::filesystem::path> m_headerFilePathList;

	// 読み込んだヘッダーファイルの内容
	// 各インクルード先で個別のメモリを保持するため、listで管理（ポインタの安定性のため）
	std::list<std::string> m_buffers;

	// ヘッダーファイルのパスがきた時
	HRESULT Open(D3D_INCLUDE_TYPE IncludeType, LPCSTR pFileName, LPCVOID pParentData, LPCVOID* ppData, UINT* pBytes) override
	{
		for (auto&& dir : m_dirs)
		{
			// 指定したヘッダーファイルが、このフォルダに存在する？
			std::filesystem::path headerFilePath = dir / pFileName;

			std::ifstream file(headerFilePath);
			if (file)
			{
				// 存在する場合、そのパスを記憶しておく
				m_headerFilePathList.push_back(headerFilePath);

				// ヘッダーファイルの中身をソースに追加するため、ファイルを読み込む
				m_buffers.emplace_back(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
				std::string& buf = m_buffers.back();

				// このヘッダーファイルの内容が、HLSLソースコードに追加されるように指示
				*ppData = buf.c_str();
				*pBytes = (uint32_t)buf.size();

				return S_OK;
			}
		}

		return S_FALSE;
	}
	HRESULT Close(LPCVOID pData) override
	{
		return S_OK;
	}
};

// HLSLファイルをコンパイルし、ファイルとして保存する
bool KdShaderPass::LoadShader(
	const std::filesystem::path& baseFolder,
	const std::filesystem::path& hlslFilename,
	const std::string& entryName,
	const std::string& shaderType,
	std::vector<D3D_SHADER_MACRO> defines,
	std::vector<char>& outputCompledBuffer,
	std::string& errorMsg)
{
	// define関係
	// 終端を追加
	defines.push_back({ nullptr, nullptr });

	// ファイルパス
	std::filesystem::path HLSLfullpath = baseFolder / hlslFilename;

	// csoファイルのパス(コンパイル済みシェーダー)
	std::string outpuFullFilename = (baseFolder / hlslFilename.stem()).generic_string() + "_" + entryName + ".cso";

	bool existCSOFile = std::filesystem::exists(outpuFullFilename);
	bool existHLSLFile = std::filesystem::exists(HLSLfullpath);
	// ファイルが存在しない
	if (existCSOFile == false && existHLSLFile == false)
	{
		outputCompledBuffer.clear();
		errorMsg = "ファイルが存在しない";
		return false;
	}

	// CSOのみ存在の場合は、それを読み込んで終了
	if (existCSOFile && existHLSLFile == false)
	{
		ReadCSOFile(outpuFullFilename, outputCompledBuffer);

		errorMsg = "";
		return true;
	}

	//★★★★★★★★★★★★★★★★★
	// 
	// HLSLファイル前処理実行
	// 
	// ※前処理とは？
	// ・HLSLファイルを解析し、ソース内で記述されている#includeなどの情報を取得。
	// ・#defineと#ifdefで、不要な部分があれば削除する。
	// ・HLSL内の#includeを全て結合し、１つのソースコードにする。
	// 
	//★★★★★★★★★★★★★★★★★

	// 前処理済みのHLSLソースコードを格納する場所
	ComPtr<ID3DBlob> preprocessBlob = nullptr;

	{
		// 追加のヘッダーフォルダパス
		ShaderIncludeClass inc;
		inc.m_dirs.push_back(baseFolder);
		inc.m_dirs.push_back(GetSystemIncludePath());	// 共通のファイルが置いているフォルダも対象にする

		// HLSLソースファイルをそのまま読み込む
		std::ifstream file(HLSLfullpath.generic_wstring().c_str(), std::ios::binary);
		auto hlslFileData = std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());

		// 読み込んだHLSLソースファイルを前処理する
		// (defineやincludeを考慮し、１つのソースファイルに結合する)
		ComPtr<ID3DBlob> errorBlob = nullptr;
		HRESULT hr = D3DPreprocess(&hlslFileData[0], hlslFileData.size(), nullptr, &defines[0], &inc, &preprocessBlob, &errorBlob);
		if (FAILED(hr))
		{
			// 失敗時
			if (errorBlob)
			{
				errorMsg = (char*)errorBlob->GetBufferPointer();
			}

			return false;
		}

		// HLSLとCSO 両方存在する場合は、更新日時をチェック
		if (existCSOFile && existHLSLFile)
		{
			//---------------------------------------------------
			// CSOファイルと比べて、
			// HLSLファイルや各ヘッダーファイルのどれかに更新があったか？
			//---------------------------------------------------

			bool neesCompile = false;

			// includeされた全ヘッダーファイル
			for (auto&& headerFilePath : inc.m_headerFilePathList)
			{
				// ヘッダーファイルと、CSOファイルの更新日時チェック
				// ヘッダーの方が新しいなら、再コンパイルが必要！
				if (CompareFileTime(headerFilePath, outpuFullFilename)) neesCompile = true;
			}

			// HLSLソースファイルと、CSOファイルの更新日時チェック
			// HLSLソースファイルの方が新しいなら、再コンパイルが必要！
			if (CompareFileTime(HLSLfullpath, outpuFullFilename)) neesCompile = true;

			// 再コンパイルが必要ないなら、CSOをそのまま読み込んで終了
			if (neesCompile == false)
			{
				ReadCSOFile(outpuFullFilename, outputCompledBuffer);

				errorMsg = "";
				return true;
			}
		}
	}


	//★★★★★★★★★★★★★★★★★
	// 
	// HLSLシェーダーコードのコンパイル
	// 
	//★★★★★★★★★★★★★★★★★

	{
		// コンパイルフラグ
		UINT flags = D3DCOMPILE_ENABLE_STRICTNESS;// | D3DCOMPILE_OPTIMIZATION_LEVEL3;
#ifdef _DEBUG
		flags |= D3DCOMPILE_DEBUG;
#endif

		// コンパイルされたシェーダーバイナリを格納する場所
		ComPtr<ID3DBlob> shaderBlob = nullptr;
		ComPtr<ID3DBlob> errorBlob = nullptr;

		// 前処理されたシェーダーコードをコンパイル
		HRESULT hr = D3DCompile(preprocessBlob->GetBufferPointer(), preprocessBlob->GetBufferSize(), nullptr, nullptr, nullptr,
			entryName.c_str(), shaderType.c_str(),
			flags, 0, &shaderBlob, &errorBlob);

		if (FAILED(hr))
		{
			// 失敗時
			if (errorBlob)
			{
				errorMsg = (char*)errorBlob->GetBufferPointer();
			}

			return false;
		}

		// コンパイルされたシェーダーバイナリを返す(コピーする)
		outputCompledBuffer.resize(shaderBlob->GetBufferSize());
		memcpy_s(outputCompledBuffer.data(), shaderBlob->GetBufferSize(), shaderBlob->GetBufferPointer(), shaderBlob->GetBufferSize());
	}

	//★★★★★★★★★★★★★★★★★
	// 
	// シェーダー内容の解析
	// 
	// ・定数バッファの情報や、テクスチャ入力の情報など、シェーダー内の詳細を知ることが出来る
	// 
	//★★★★★★★★★★★★★★★★★
	if (outputCompledBuffer.size() > 0)
	{
		// コンパイル済みシェーダーから、詳細情報を取得する
		CreateLayoutFromShader(outputCompledBuffer);
	}

	//★★★★★★★★★★★★★★★★★
	// 
	// CSOファイルファイル保存
	// 
	//★★★★★★★★★★★★★★★★★
	// コンパイル済みシェーダーを、csoファイルファイルに保存する
	std::ofstream ofs(outpuFullFilename, std::ios::binary);
	if (ofs)
	{
		ofs.write(&outputCompledBuffer[0], outputCompledBuffer.size());
	}

	errorMsg = "";
	return true;
}

void KdShaderPass::ReadCSOFile(const std::filesystem::path& filename, std::vector<char>& outputCompledBuffer)
{
	outputCompledBuffer.clear();

	//------------------------
	// コンパイル済みシェーダーファイルの読み込み
	//------------------------
	std::ifstream file(filename, std::ios::binary);
	if (!file) return;

	// ファイル読み込み
	outputCompledBuffer = std::vector(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());

	//------------------------
	// コンパイル済みシェーダーから、
	// 詳細情報を取得する
	//------------------------
	if (outputCompledBuffer.size() > 0)
	{
		CreateLayoutFromShader(outputCompledBuffer);
	}
}



// 変数情報を再帰的に取得する関数
void GetVariableInfo(ID3D11ShaderReflectionType* pType, D3D11_SHADER_VARIABLE_DESC& variDesc, KdConstantBufferLayoutInfo::VariableData& data)
{
	data.Name = variDesc.Name;
	data.StartOffset = variDesc.StartOffset;
	data.ByteSize = variDesc.Size;

	// 型情報取得
	D3D11_SHADER_TYPE_DESC typeDesc;
	pType->GetDesc(&typeDesc);

	// 行数と桁数
	data.Rows = typeDesc.Rows;
	data.Columns = typeDesc.Columns;
	data.Elements = typeDesc.Elements;

	// 型判定
	switch (typeDesc.Type)
	{
	case D3D_SVT_FLOAT:
		data.Type = KdConstantBufferLayoutInfo::Float;
		if (typeDesc.Class == D3D_SVC_MATRIX_ROWS || typeDesc.Class == D3D_SVC_MATRIX_COLUMNS)
		{
			// 行列
		}
		break;
	case D3D_SVT_INT:
		data.Type = KdConstantBufferLayoutInfo::Int;
		break;
	case D3D_SVT_BOOL:
		data.Type = KdConstantBufferLayoutInfo::Bool;
		break;
	case D3D_SVT_UINT:
		data.Type = KdConstantBufferLayoutInfo::UInt;
		break;
	case D3D_SVT_DOUBLE:
		data.Type = KdConstantBufferLayoutInfo::Double;
		break;
	default:
		data.Type = KdConstantBufferLayoutInfo::Unknown;
		break;
	}

	// クラス判定で構造体を検知
	if (typeDesc.Class == D3D_SVC_STRUCT)
	{
		data.Type = KdConstantBufferLayoutInfo::Struct;
	}

	// 構造体の場合、メンバ変数を再帰的に取得
	if (data.Type == KdConstantBufferLayoutInfo::Struct)
	{
		for (uint32_t i = 0; i < typeDesc.Members; ++i)
		{
			// メンバ変数名取得
			auto pMemberName = pType->GetMemberTypeName(i);
			auto pMemberType = pType->GetMemberTypeByIndex(i);

			D3D11_SHADER_TYPE_DESC memberTypeDesc;
			pMemberType->GetDesc(&memberTypeDesc);

			// メンバ変数の詳細情報は、親のオフセットなどを考慮する必要があるが、
			// D3DReflectのAPI仕様上、GetMemberTypeByIndexで取得できるのは型情報のみ。
			// オフセットを知るには、親変数のインターフェースからGetMemberByIndexする必要があるが、
			// ここではID3D11ShaderReflectionTypeしか持っていないため、少し工夫が必要。
			// しかし、D3DReflectでは構造体のメンバ変数のオフセットは、構造体先頭からのオフセットになるため、
			// 単純な再帰では絶対オフセットが取れない可能性がある。
			// 今回は簡易実装として、構造体の子要素のリストアップにとどめる。
			// ※厳密なオフセット計算が必要な場合は、ID3D11ShaderReflectionVariableインターフェースを渡す設計にする必要がある。

			// 修正: ID3D11ShaderReflectionTypeからはメンバ変数の名前やオフセットが直接取れないため、
			// ここでの完全な再帰実装は複雑になる。
			// 一旦、構造体であることをマークするのみとする。
		}
	}
}

void KdShaderPass::CreateLayoutFromShader(const std::vector<char>& compiledBuffer)
{
	//==========================================
	// 
	// コンパイル済みシェーダーから、詳細情報を取得する
	// 
	//==========================================
	ComPtr<ID3D11ShaderReflection> reflection;
	if (SUCCEEDED(D3DReflect(&compiledBuffer[0], compiledBuffer.size(), IID_ID3D11ShaderReflection, (void**)&reflection)))
	{
		// シェーダーの情報
		D3D11_SHADER_DESC shaderDesc;
		reflection->GetDesc(&shaderDesc);

		// リソースのバインド情報
		for (uint32_t iBind = 0; iBind < shaderDesc.BoundResources; iBind++)
		{
			// バインド情報
			D3D11_SHADER_INPUT_BIND_DESC bindDesc;
			reflection->GetResourceBindingDesc(iBind, &bindDesc);

			// 定数バッファかつ0番目にバインドされているヤツ
			if (bindDesc.Type == D3D_SIT_CBUFFER)
			{
				KdConstantBufferLayoutInfo cbInfo;

				// 定数バッファ名から情報取得
				auto pCB = reflection->GetConstantBufferByName(bindDesc.Name);
				D3D11_SHADER_BUFFER_DESC cbDesc;
				pCB->GetDesc(&cbDesc);

				// 定数バッファのサイズを記憶しておく
				cbInfo.SetBufferSize(cbDesc.Size);

				// 半透明判定
				std::string cbName = bindDesc.Name;
				if (cbName.size() >= 12 && cbName.substr(cbName.size() - 12) == "_Transparent")
				{
					cbInfo.SetTransparent(true);
				}

				// 定数バッファ内の情報
				for (uint32_t i = 0; i < cbDesc.Variables; i++)
				{
					auto pVariable = pCB->GetVariableByIndex(i);
					D3D11_SHADER_VARIABLE_DESC variDesc;
					pVariable->GetDesc(&variDesc);

					// 型情報
					auto pType = pVariable->GetType();

					// 情報を覚える
					KdConstantBufferLayoutInfo::VariableData data;
					GetVariableInfo(pType, variDesc, data);
					if (variDesc.DefaultValue)
					{
						const auto* bytes = static_cast<const char*>(variDesc.DefaultValue);
						data.DefaultValue.assign(bytes, bytes + variDesc.Size);
					}

					cbInfo.SetVariableData(data);
				}

				// 登録
				m_cbLayouts[bindDesc.BindPoint] = cbInfo;
			}
			else
			{
				KdResourceInputLayoutInfo info = {};
				info.m_bindIdx = bindDesc.BindPoint;
				info.m_name = bindDesc.Name;

				switch (bindDesc.Type)
				{
				case D3D_SIT_TEXTURE:
					info.m_type = KdResourceInputLayoutInfo::Texture;
					break;
				case D3D_SIT_SAMPLER:
					info.m_type = KdResourceInputLayoutInfo::Sampler;
					break;
				case D3D_SIT_UAV_RWTYPED:
				case D3D_SIT_UAV_RWSTRUCTURED:
				case D3D_SIT_UAV_RWBYTEADDRESS:
				case D3D_SIT_UAV_APPEND_STRUCTURED:
				case D3D_SIT_UAV_CONSUME_STRUCTURED:
				case D3D_SIT_UAV_RWSTRUCTURED_WITH_COUNTER:
					info.m_type = KdResourceInputLayoutInfo::UAV;
					break;
				case D3D_SIT_STRUCTURED:
				case D3D_SIT_BYTEADDRESS:
					info.m_type = KdResourceInputLayoutInfo::StructuredBuffer;
					break;
				default:
					// その他は一旦テクスチャ扱いか、無視するか
					break;
				}

				// 登録
				m_resourceInfos[bindDesc.BindPoint] = info;

				// 用途判定
				// 末尾が _normal なら法線
				if (info.m_name.size() >= 7 && info.m_name.substr(info.m_name.size() - 7) == "_normal")
				{
					m_resourceInfos[bindDesc.BindPoint].m_usage = KdResourceInputLayoutInfo::Normal;
				}
				// 末尾が _white なら白
				else if (info.m_name.size() >= 6 && info.m_name.substr(info.m_name.size() - 6) == "_white")
				{
					m_resourceInfos[bindDesc.BindPoint].m_usage = KdResourceInputLayoutInfo::White;
				}
			}
		}
	}
}

bool KdShaderPass::CreateVS(const std::vector<char>& compiledBuffer)
{
	// シェーダー作成
	if (FAILED(D3D.GetDev()->CreateVertexShader(&compiledBuffer[0], compiledBuffer.size(), nullptr, &m_VS)))
	{
		assert(0 && "頂点シェーダー作成失敗");
		return false;
	}
	return true;
}

bool KdShaderPass::CreateInputLayout(const std::vector<char>& compiledBuffer, std::vector<D3D11_INPUT_ELEMENT_DESC> inputLayout, bool assertOnFailure)
{
	ComPtr<ID3D11ShaderReflection> reflection;

	// 入力レイアウトが指定されていない場合、自動生成を試みる
	if (inputLayout.empty())
	{
		if (FAILED(D3DReflect(&compiledBuffer[0], compiledBuffer.size(), IID_ID3D11ShaderReflection, (void**)&reflection)))
		{
			if (assertOnFailure) assert(0 && "Shader Reflection Creation Failed");
			return false;
		}

		D3D11_SHADER_DESC shaderDesc;
		reflection->GetDesc(&shaderDesc);

		for (uint32_t i = 0; i < shaderDesc.InputParameters; ++i)
		{
			D3D11_SIGNATURE_PARAMETER_DESC paramDesc;
			reflection->GetInputParameterDesc(i, &paramDesc);

			D3D11_INPUT_ELEMENT_DESC elementDesc = {};
			elementDesc.SemanticName = paramDesc.SemanticName;
			elementDesc.SemanticIndex = paramDesc.SemanticIndex;
			elementDesc.InputSlot = 0;
			elementDesc.AlignedByteOffset = 0; // 各要素は別々のバッファ(スロット)の先頭にあるため0
			elementDesc.InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
			elementDesc.InstanceDataStepRate = 0;

			// セマンティック名からスロット番号を決定
			std::string semanticName = paramDesc.SemanticName;
			if (semanticName == "POSITION")			elementDesc.InputSlot = 0;
			else if (semanticName == "TEXCOORD")	elementDesc.InputSlot = 1;
			else if (semanticName == "TANGENT")		elementDesc.InputSlot = 2;
			else if (semanticName == "NORMAL")		elementDesc.InputSlot = 3;
			else if (semanticName == "COLOR")		elementDesc.InputSlot = 4;
			else if (semanticName == "SKININDEX")	elementDesc.InputSlot = 3; // SkinningShader用
			else if (semanticName == "SKINWEIGHT")	elementDesc.InputSlot = 4; // SkinningShader用

			// マスクから成分数を判定
			int componentCount = 0;
			if (paramDesc.Mask & 1) componentCount++;
			if (paramDesc.Mask & 2) componentCount++;
			if (paramDesc.Mask & 4) componentCount++;
			if (paramDesc.Mask & 8) componentCount++;

			// 型と成分数からフォーマットを決定
			if (paramDesc.ComponentType == D3D_REGISTER_COMPONENT_FLOAT32)
			{
				if (componentCount == 1) elementDesc.Format = DXGI_FORMAT_R32_FLOAT;
				else if (componentCount == 2) elementDesc.Format = DXGI_FORMAT_R32G32_FLOAT;
				else if (componentCount == 3) elementDesc.Format = DXGI_FORMAT_R32G32B32_FLOAT;
				else if (componentCount == 4) elementDesc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
			}
			else if (paramDesc.ComponentType == D3D_REGISTER_COMPONENT_SINT32)
			{
				if (componentCount == 1) elementDesc.Format = DXGI_FORMAT_R32_SINT;
				else if (componentCount == 2) elementDesc.Format = DXGI_FORMAT_R32G32_SINT;
				else if (componentCount == 3) elementDesc.Format = DXGI_FORMAT_R32G32B32_SINT;
				else if (componentCount == 4) elementDesc.Format = DXGI_FORMAT_R32G32B32A32_SINT;
			}
			else if (paramDesc.ComponentType == D3D_REGISTER_COMPONENT_UINT32)
			{
				if (componentCount == 1) elementDesc.Format = DXGI_FORMAT_R32_UINT;
				else if (componentCount == 2) elementDesc.Format = DXGI_FORMAT_R32G32_UINT;
				else if (componentCount == 3) elementDesc.Format = DXGI_FORMAT_R32G32B32_UINT;
				else if (componentCount == 4) elementDesc.Format = DXGI_FORMAT_R32G32B32A32_UINT;
			}

			// COLORの場合は、バッファ側がR8G8B8A8_UNORMであることが多いため、強制的に合わせる
			// ※シェーダー側がfloat4でも、InputAssemblerが自動変換してくれる
			if (semanticName == "COLOR" && componentCount == 4)
			{
				elementDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			}
			// 座標・法線・接線は、フレームワークの仕様上 Vector3 (float3) で固定
			// シェーダー側で float4 を要求していても、IAが自動的に w=1 を補完してくれるため、
			// バッファの型である float3 に合わせる必要がある。
			else if (semanticName == "POSITION" || semanticName == "NORMAL" || semanticName == "TANGENT")
			{
				elementDesc.Format = DXGI_FORMAT_R32G32B32_FLOAT;
			}
			// スキンインデックスは uint16_t x 4
			else if (semanticName == "SKININDEX")
			{
				elementDesc.Format = DXGI_FORMAT_R16G16B16A16_UINT;
			}
			// スキンウェイトは float x 4 (これは自動判定で合うはずだが念のため)
			else if (semanticName == "SKINWEIGHT")
			{
				elementDesc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
			}

			inputLayout.push_back(elementDesc);
		}
	}

	// 頂点入力レイアウト作成
	if (inputLayout.empty()) return false;
	if (FAILED(D3D.GetDev()->CreateInputLayout(
		&inputLayout[0],								// 入力エレメント先頭アドレス
		(uint32_t)inputLayout.size(),				// 入力エレメント数
		&compiledBuffer[0],						// 頂点バッファのバイナリデータ
		(uint32_t)compiledBuffer.size(),		// 上記のバッファサイズ
		&m_inputLayout))					// 
		)
	{
		if (assertOnFailure) assert(0 && "CreateInputLayout作成失敗");
		return false;
	}

	return true;
}

bool KdShaderPass::CreateGS(const std::vector<char>& compiledBuffer)
{
	// シェーダー作成
	if (FAILED(D3D.GetDev()->CreateGeometryShader(&compiledBuffer[0], compiledBuffer.size(), nullptr, &m_GS)))
	{
		assert(0 && "ジオメトリシェーダー作成失敗");
		return false;
	}
	return true;
}

bool KdShaderPass::CreatePS(const std::vector<char>& compiledBuffer)
{
	// シェーダー作成
	if (FAILED(D3D.GetDev()->CreatePixelShader(&compiledBuffer[0], compiledBuffer.size(), nullptr, &m_PS)))
	{
		assert(0 && "ピクセルシェーダー作成失敗");
		return false;
	}
	return true;
}

bool KdShader::LoadShaderFromIDAndSetPass(const std::string& shaderGuid,
	uint32_t passIndex, const std::string& passName,
	const std::string& vsProcName, const std::string& psProcName, const std::string& gsProcName,
	std::string* errorMsg)
{
	if (errorMsg) errorMsg->clear();
	auto fail = [&](const std::string& message) {
		if (errorMsg) *errorMsg = message;
		else MessageBoxA(nullptr, message.c_str(), "Shader initialization failed", MB_OK | MB_ICONSTOP);
		return false;
		};
	if (shaderGuid.empty()) return fail("Shader GUID is empty.");
	auto& assets = KdAssetManager::GetInstance();
	std::filesystem::path sourcePath = assets.GetFilePathWithGuid(shaderGuid);
	if (sourcePath.empty())
	{
		// Framework初期化前の呼び出しにも対応。解決済みなら再走査しない。
		assets.CreateRuntimeData();
		sourcePath = assets.GetFilePathWithGuid(shaderGuid);
	}
	if (sourcePath.empty()) return fail("Shader GUID not found: " + shaderGuid);
	if (sourcePath.extension() != ".hlsl") return fail("Expected an HLSL GUID: " + shaderGuid);

	// 既存パスがある場合も、今回のロード成功を独立して判定する。
	KdShader candidate;
	candidate.LoadShaderAndSetPass(sourcePath.parent_path().string(), sourcePath.filename().string(),
		passIndex, passName, vsProcName, psProcName, gsProcName);
	auto pass = candidate.GetPass(passIndex);
	if (!pass)
	{
		// コンパイル等のエラーはLoadShaderAndSetPass側で表示済み。
		if (errorMsg) *errorMsg = "Failed to load shader pass: " + passName;
		return false;
	}
	pass->m_loadInfo.shaderGuid = shaderGuid;
	SetPass(passIndex, pass);
	return true;
}

void KdShader::LoadShaderAndSetPass(const std::string& folderPath, const std::string& hlslFilename,
	uint32_t passIndex, const std::string& passName,
	const std::string& vsProcName, const std::string& psProcName, const std::string& gsProcName)
{
	auto pass = std::make_shared<KdShaderPass>();
	pass->m_name = passName;

	std::vector<char> compiledBuffer;
	std::string errorMsg;

	// 頂点シェーダ
	if (vsProcName.empty() == false)
	{
		if (pass->LoadShader(folderPath, hlslFilename, vsProcName.c_str(), "vs_5_0", {}, compiledBuffer, errorMsg) == false)
		{
			MessageBoxA(NULL, errorMsg.c_str(), "シェーダーコンパイルエラー", MB_ICONERROR | MB_OK);
			return;
		}

		// 頂点シェーダー作成
		if (pass->CreateVS(compiledBuffer) == false)return;
		// 頂点入力レイアウト作成
		if (pass->CreateInputLayout(compiledBuffer) == false)return;
	}

	// ピクセルシェーダ
	if (psProcName.empty() == false)
	{
		if (pass->LoadShader(folderPath, hlslFilename, psProcName.c_str(), "ps_5_0", {}, compiledBuffer, errorMsg) == false)
		{
			MessageBoxA(NULL, errorMsg.c_str(), "シェーダーコンパイルエラー", MB_ICONERROR | MB_OK);
			return;
		}

		// ピクセルシェーダー作成
		if (pass->CreatePS(compiledBuffer) == false)return;
	}

	// ジオメトリシェーダ
	if (gsProcName.empty() == false)
	{
		if (pass->LoadShader(folderPath, hlslFilename, gsProcName.c_str(), "gs_5_0", {}, compiledBuffer, errorMsg) == false)
		{
			MessageBoxA(NULL, errorMsg.c_str(), "シェーダーコンパイルエラー", MB_ICONERROR | MB_OK);
			return;
		}

		// ジオメトリシェーダー作成
		if (pass->CreateGS(compiledBuffer) == false)return;
	}

	// ロード情報を記憶しておく
	pass->m_loadInfo.folderPath = folderPath;
	pass->m_loadInfo.hlslFilename = hlslFilename;
	pass->m_loadInfo.passIndex = passIndex;
	pass->m_loadInfo.passName = passName;
	pass->m_loadInfo.vsProcName = vsProcName;
	pass->m_loadInfo.psProcName = psProcName;
	pass->m_loadInfo.gsProcName = gsProcName;

	// パスを追加
	SetPass(passIndex, pass);


}

bool KdShader::LoadCSOPasses(const std::vector<CsoPassDefinition>& definitions, std::string& errorMsg)
{
	errorMsg.clear();
	try
	{
		if (definitions.empty()) { errorMsg = "No CSO passes specified."; return false; }
		KdShader candidate;
		for (const auto& definition : definitions)
		{
			if (definition.tag > DepthOnly || candidate.GetPass(definition.tag))
			{
				errorMsg = "Invalid or duplicate model pass."; return false;
			}
			auto pass = std::make_shared<KdShaderPass>();
			pass->m_name = definition.tag == Forward ? "Forward" : definition.tag == ShadowCaster ? "ShadowCaster" : "DepthOnly";
			const std::string paths[] = { definition.vs, definition.gs, definition.ps };
			const D3D11_SHADER_VERSION_TYPE types[] = { D3D11_SHVER_VERTEX_SHADER, D3D11_SHVER_GEOMETRY_SHADER, D3D11_SHVER_PIXEL_SHADER };
			ComPtr<ID3D11ShaderReflection> previous;
			for (int stage = 0; stage < 3; ++stage)
			{
				const auto& path = paths[stage];
				if (path.empty())
				{
					if (stage == 0 || (stage == 2 && definition.tag == Forward))
					{
						errorMsg = pass->m_name + ": VS and Forward PS are required."; return false;
					}
					continue;
				}
				if (std::filesystem::path(path).extension() != ".cso") { errorMsg = "Select a .cso file: " + path; return false; }
				std::ifstream file(path, std::ios::binary);
				std::vector<char> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
				ComPtr<ID3D11ShaderReflection> reflection;
				if (bytes.empty() || FAILED(D3DReflect(bytes.data(), bytes.size(), IID_ID3D11ShaderReflection, reinterpret_cast<void**>(reflection.GetAddressOf()))))
				{
					errorMsg = "Unreadable or invalid CSO: " + path; return false;
				}
				D3D11_SHADER_DESC desc = {};
				reflection->GetDesc(&desc);
				if (D3D11_SHVER_GET_TYPE(desc.Version) != types[stage])
				{
					errorMsg = "Wrong shader stage in CSO: " + path; return false;
				}
				if (previous)
				{
					D3D11_SHADER_DESC upstream = {};
					previous->GetDesc(&upstream);
					for (UINT i = 0; i < desc.InputParameters; ++i)
					{
						D3D11_SIGNATURE_PARAMETER_DESC input = {};
						reflection->GetInputParameterDesc(i, &input);
						if (input.SystemValueType != D3D_NAME_UNDEFINED) continue;
						bool matched = false;
						for (UINT j = 0; j < upstream.OutputParameters; ++j)
						{
							D3D11_SIGNATURE_PARAMETER_DESC output = {};
							previous->GetOutputParameterDesc(j, &output);
							if (_stricmp(input.SemanticName, output.SemanticName) == 0 && input.SemanticIndex == output.SemanticIndex &&
								input.ComponentType == output.ComponentType && (input.Mask & output.Mask) == input.Mask) matched = true;
						}
						if (!matched) { errorMsg = "CSO input/output mismatch: " + path + " / " + input.SemanticName; return false; }
					}
				}
				HRESULT result;
				if (stage == 0)
				{
					result = D3D.GetDev()->CreateVertexShader(bytes.data(), bytes.size(), nullptr, &pass->m_VS);
					if (FAILED(result) || !pass->CreateInputLayout(bytes, {}, false))
					{
						errorMsg = "Cannot create model VS/input layout: " + path; return false;
					}
				}
				else if (stage == 1) result = D3D.GetDev()->CreateGeometryShader(bytes.data(), bytes.size(), nullptr, &pass->m_GS);
				else result = D3D.GetDev()->CreatePixelShader(bytes.data(), bytes.size(), nullptr, &pass->m_PS);
				if (FAILED(result)) { errorMsg = "Cannot create GPU shader: " + path; return false; }
				pass->CreateLayoutFromShader(bytes);
				previous = reflection;
			}
			candidate.SetPass(definition.tag, pass);
		}
		if (!candidate.GetPass(Forward)) { errorMsg = "Forward pass is required."; return false; }
		auto saved = definitions;
		m_passes = std::move(candidate.m_passes);
		m_csoDefinitions = std::move(saved);
		m_definitionPath.clear();
		++m_revision;
		return true;
	}
	catch (const std::exception& exception) { errorMsg = exception.what(); return false; }
}

bool KdShader::LoadDefinition(std::filesystem::path filename, std::string& errorMsg)
{
	errorMsg.clear();
	try
	{
		std::ifstream input(filename);
		if (!input) { errorMsg = "Cannot open shader definition: " + filename.generic_string(); return false; }
		nlohmann::json definition;
		input >> definition;
		const auto& passes = definition.at("Passes");
		if (!passes.is_array() || passes.empty()) { errorMsg = "Passes must be a non-empty array."; return false; }
		const auto source = definition.value("Source", std::string());
		const auto name = definition.value("Name", filename.stem().string());
		if (definition.value("Format", std::string()) == "CSO")
		{
			std::vector<CsoPassDefinition> csoPasses;
			for (const auto& item : passes)
			{
				const auto tag = item.at("Tag").get<std::string>();
				uint32_t index;
				if (tag == "Forward") index = Forward;
				else if (tag == "ShadowCaster") index = ShadowCaster;
				else if (tag == "DepthOnly") index = DepthOnly;
				else { errorMsg = "Unknown CSO model pass: " + tag; return false; }
				auto resolve = [&](const char* stage) {
					const auto ref = item.value(stage, nlohmann::json(""));
					const auto path = ref.is_string() ? ref.get<std::string>() : ref.value("Path", std::string());
					if (ref.is_object())
					{
						const auto guid = ref.value("Guid", std::string());
						if (!guid.empty())
						{
							const auto resolved = KdAssetManager::GetInstance().GetFilePathWithGuid(guid);
							if (!resolved.empty()) return resolved;
							if (path.empty()) throw std::runtime_error("Cannot resolve CSO GUID: " + guid);
						}
					}
					return path.empty() ? path : (filename.parent_path() / path).lexically_normal().generic_string();
					};
				csoPasses.push_back({ index, resolve("VS"), resolve("PS"), resolve("GS") });
			}
			if (!LoadCSOPasses(csoPasses, errorMsg)) return false;
			m_csoDefinitions.clear(); // Reload the definition, including changed file references.
			m_definitionPath = filename.lexically_normal();
			m_name = name;
			return true;
		}
		KdShader candidate;
		for (const auto& item : passes)
		{
			const auto tag = item.at("Tag").get<std::string>();
			uint32_t index;
			if (tag == "Forward") index = Forward;
			else if (tag == "ShadowCaster") index = ShadowCaster;
			else if (tag == "DepthOnly") index = DepthOnly;
			else if (tag == "Sprite") index = Sprite;
			else { errorMsg = "Unknown pass Tag: " + tag; return false; }
			if (candidate.GetPass(index)) { errorMsg = "Duplicate pass Tag: " + tag; return false; }
			const auto sourcePath = item.value("Source", source);
			if (sourcePath.empty()) { errorMsg = tag + ": Source is required."; return false; }
			const auto file = (filename.parent_path() / sourcePath).lexically_normal();
			const auto vs = item.at("VS").get<std::string>();
			const auto ps = item.value("PS", std::string());
			const auto gs = item.value("GS", std::string());
			if (vs.empty()) { errorMsg = tag + ": VS is required."; return false; }
			auto pass = std::make_shared<KdShaderPass>();
			pass->m_name = item.value("Name", tag);
			std::vector<char> bytes;
			auto load = [&](const std::string& entry, const char* profile) {
				if (!pass->LoadShader(file.parent_path(), file.filename(), entry, profile, {}, bytes, errorMsg) || bytes.empty())
				{
					errorMsg = tag + " / " + entry + ": " + (errorMsg.empty() ? "Empty shader bytecode." : errorMsg);
					return false;
				}
				return true;
				};
			if (!load(vs, "vs_5_0")) return false;
			if (!pass->CreateVS(bytes) || !pass->CreateInputLayout(bytes)) { errorMsg = tag + ": Cannot create VS/input layout."; return false; }
			if (!ps.empty())
			{
				if (!load(ps, "ps_5_0")) return false;
				if (!pass->CreatePS(bytes)) { errorMsg = tag + ": Cannot create PS."; return false; }
			}
			if (!gs.empty())
			{
				if (!load(gs, "gs_5_0")) return false;
				if (!pass->CreateGS(bytes)) { errorMsg = tag + ": Cannot create GS."; return false; }
			}
			pass->m_loadInfo = { file.parent_path().string(), file.filename().string(), static_cast<int32_t>(index), pass->m_name, vs, ps, gs };
			candidate.SetPass(index, pass);
		}
		m_passes = std::move(candidate.m_passes);
		m_name = name;
		m_definitionPath = filename.lexically_normal();
		m_csoDefinitions.clear();
		++m_revision;
		return true;
	}
	catch (const std::exception& exception)
	{
		errorMsg = filename.generic_string() + ": " + exception.what();
		return false;
	}
}

bool KdShader::ReloadShader(std::string* errorMsg)
{
	if (errorMsg) errorMsg->clear();
	if (!m_csoDefinitions.empty())
	{
		std::string error;
		const bool loaded = LoadCSOPasses(m_csoDefinitions, error);
		if (errorMsg) *errorMsg = error;
		return loaded;
	}
	if (!m_definitionPath.empty())
	{
		std::string error;
		const auto registeredName = m_name;
		const bool loaded = LoadDefinition(m_definitionPath, error);
		m_name = registeredName;
		if (errorMsg) *errorMsg = error;
		return loaded;
	}
	KdShader candidate;
	for (auto&& pass : m_passes)
	{
		if (!pass) continue;
		if (!pass->m_loadInfo.shaderGuid.empty())
		{
			const auto& info = pass->m_loadInfo;
			if (!candidate.LoadShaderFromIDAndSetPass(info.shaderGuid, info.passIndex, info.passName,
				info.vsProcName, info.psProcName, info.gsProcName, errorMsg)) return false;
			continue;
		}
		candidate.LoadShaderAndSetPass(
			pass->m_loadInfo.folderPath,
			pass->m_loadInfo.hlslFilename,
			pass->m_loadInfo.passIndex,
			pass->m_loadInfo.passName,
			pass->m_loadInfo.vsProcName,
			pass->m_loadInfo.psProcName,
			pass->m_loadInfo.gsProcName
		);
		if (!candidate.GetPass(pass->m_loadInfo.passIndex))
		{
			if (errorMsg) *errorMsg = "Failed to reload pass: " + pass->m_name;
			return false;
		}
	}
	m_passes = std::move(candidate.m_passes);
	++m_revision;
	return true;
}
