# 반응 메커니즘과 평형

**메커니즘**에서 예제를 고른 뒤 **단계 · 농도 계산**을 누르면 분자 수준의 변화와 세 화학종의 농도 곡선을 볼 수 있습니다. **비교 기준으로 고정**을 누른 뒤 k₂를 줄여 다시 계산하면 중간체가 얼마나 오래 남는지 비교할 수 있습니다. 점선은 고정한 실행, 실선은 현재 실행입니다. 프로젝트에는 두 실행과 입력 초안이 함께 저장됩니다.

## 분자 수준에서 읽는 두 예제

아세트산 에틸의 비누화에서는 염기의 첨가로 사면체 중간체가 생깁니다. 이 중간체가 붕괴하여 아세트산과 에톡사이드가 생기고, 양성자 이동으로 아세트산 이온과 에탄올이 됩니다. 모형에서 A는 에스터, I는 사면체 중간체, P는 아세트산 이온입니다. 수산화 이온이 과량인 경우를 가정하고 마지막 두 변화를 한 유효 단계로 묶습니다. [OpenStax Organic Chemistry §21.6](https://openstax.org/books/organic-chemistry/pages/21-6-chemistry-of-esters)

탄산 예제에서는 용해된 CO₂가 물과 반응하여 H₂CO₃가 되고, 탄산이 물에 양성자를 주면 HCO₃⁻와 H₃O⁺가 생깁니다. 수용액의 두 반응은 모두 가역적입니다. 그래프는 CO₂, H₂CO₃, HCO₃⁻의 순서로 정방향만 남긴 교육용 모형입니다. 실제 pH별 조성을 구하려면 역반응과 추가 산 해리도 고려해야 합니다. [USGS, Fundamentals of Aqueous Geochemistry](https://pubs.usgs.gov/of/2003/ofr-03-210/Section508/IB_Fundamentals-508.pdf)

## 연속 1차 모형

일정한 부피와 온도에서 A → I → P를 가정합니다. 시작 농도는 [A]₀ = C₀, [I]₀ = [P]₀ = 0입니다. 속도식은 d[A]/dt = −k₁[A], d[I]/dt = k₁[A] − k₂[I], d[P]/dt = k₂[I]입니다. k₁과 k₂는 사용자가 지정하는 예시값이며, 화학 반응 규칙에서 측정값을 가져오지 않습니다.

| 조건 | 중간체 농도 [I](t) |
| --- | --- |
| k₁ ≠ k₂ | C₀ k₁ (exp(−k₁t) − exp(−k₂t)) / (k₂ − k₁) |
| k₁ = k₂ = k | C₀ kt exp(−kt) |

[A](t) = C₀ exp(−k₁t)이며 [A] + [I] + [P] = C₀입니다. 계산은 속도 상수가 가까울 때 `expm1`으로 지수함수 차이를 평가합니다. 아주 이른 시간의 생성물은 C₀ k₁k₂t²/2로 시작하므로 이 영역에서는 급수로 계산합니다. k₁ = 0이면 반응이 시작되지 않으며, k₂ = 0이면 중간체에서 멈춥니다.

농도 범위는 0–1000 mol/L, 속도 상수는 각각 0–10⁶ s⁻¹, 관찰 시간은 10⁻⁶–10⁷ s입니다. 이 범위는 모형이 허용하는 계산 입력입니다. 결과는 같은 시간 간격의 101개 점으로, 관찰 시간이 중간체의 수명보다 훨씬 길면 점 사이의 최댓값이 그래프에 나타나지 않을 수 있습니다.

## 독립적인 열역학 계산

절대온도 T와 같은 온도에서의 활동도 기준 무차원 평형 상수 K°를 입력하면 ΔᵣG° = −RT ln K°를 계산합니다. R = 0.00831446261815324 kJ/(mol·K)입니다. T는 1–5000 K, K°는 10⁻³⁰⁰–10³⁰⁰ 범위입니다. 298.15 K에서 K° = 10이면 ΔᵣG°는 약 −5.708 kJ/mol입니다. 연속 반응의 두 정방향 속도 상수만으로 K°를 정할 수 없습니다. [IUPAC Gold Book, standard equilibrium constant](https://goldbook.iupac.org/terms/view/S05915)

## 반응식에 적용할 수 있는 구조 규칙

**반응식 → 규칙 목록 열기**에서 아래 예제를 선택합니다. 각 SMILES를 분자 편집기에서 가져온 뒤 반응물로 한 번씩 추가합니다. 미리 보기에서 모든 생성물과 원자·전하 보존을 확인하고 **적용**을 누릅니다. 표는 r12의 에스터 가수분해·에스터화 규칙에 추가된 네 가지 v1 규칙입니다.

| 규칙 ID | 반응물 SMILES | 생성물 SMILES |
| --- | --- | --- |
| `ethyl-acetate-saponification` | `CCOC(C)=O`, `[OH-]` | `CC(=O)[O-]`, `CCO` |
| `carbon-dioxide-hydration` | `O=C=O`, `O` | `O=C(O)O` |
| `carbonic-acid-dehydration` | `O=C(O)O` | `O=C=O`, `O` |
| `carbonic-acid-dissociation` | `O=C(O)O`, `O` | `O=C([O-])O`, `[OH3+]` |

암시적 수소를 사용하므로 양성자 이동은 무거운 원자 간 결합 변화 목록에 표시되지 않습니다. 원자 지도에는 원래 무거운 원자와 동위원소가 보존됩니다. 규칙은 입력 구조와 전하를 엄격하게 대조합니다. 반응 수율이나 평형에서의 생성물 비율은 별도의 정보가 필요합니다.

## 작업자 입력과 출력

`mechanism` 요청의 `operation`은 `trajectory` 또는 `equilibrium`입니다. 유효하지 않은 입력에는 한국어 설명이 반환됩니다.

```json
{"id":"steps","mechanism":{"operation":"trajectory","example":"ester","a0_m":1,"k1_s":0.1,"k2_s":0.04,"duration_s":60}}
{"id":"dg","mechanism":{"operation":"equilibrium","temperature_k":298.15,"k_standard":10}}
```

`trajectory`의 `example`은 `ester` 또는 `carbonate`입니다. 성공 응답의 `mechanism` 객체에는 버전, 입력 사본, 단계별 식과 변화, 중간체, 가정, 출처, 그리고 `time_s`, `a_m`, `i_m`, `p_m`로 구성된 `points`가 들어 있습니다. `equilibrium`은 입력 온도·평형 상수와 `delta_g_kj_mol`, 버전, 출처를 반환합니다.
