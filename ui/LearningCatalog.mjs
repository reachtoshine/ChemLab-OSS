import * as Index from "./LearningIndex.mjs"

function lesson(id, title, subject, minutes, standard, target, value, task, question, interpretation, limit, pro) {
    const source = subject === "원자핵" ? "NUBASE2020 · CODATA 2022" :
        subject === "입자물리" ? "Particle Data Group 2025" :
        ["molecule","library","isomers"].includes(target) ? "RDKit · ChemLab 구조 자료" : "ChemLab 교실 반응 모형"

    return {id:id,title:title,subject:subject,minutes:minutes,standard:standard,target:target,value:value,
            task:task,question:question,interpretation:interpretation,limit:limit,pro:!!pro,source:source}
}

export const lessons = [
    lesson("water","물의 굽은 구조","화학",3,"12화학02-03","molecule","O","3D를 생성하고 H–O–H 순서로 세 원자를 선택해 각도를 재세요.","결합이 두 개면 왜 직선이 되지 않을까요?","산소의 비공유 전자쌍까지 고려하면 굽은 구조를 설명할 수 있습니다.","각도는 계산한 기하 구조의 값입니다."),
    lesson("methane","메테인의 정사면체","화학",4,"12화학02-03","molecule","C","3D를 회전한 뒤 서로 다른 H–C–H 각도를 비교하세요.","어느 방향에서 보아도 네 결합이 같은 평면에 있을까요?","네 결합은 공간에서 정사면체 방향을 향합니다.","2D 구조식의 화면상 각도는 실제 결합각을 뜻하지 않습니다."),
    lesson("ammonia","암모니아의 삼각뿔","화학",4,"12화학02-03","molecule","N","3D를 돌려 N과 세 H의 상대 위치를 보고 H–N–H 각도를 재세요.","메테인과 전자쌍 배치가 비슷해도 분자 모양은 왜 다를까요?","비공유 전자쌍 하나가 있어 세 결합이 삼각뿔을 이룹니다.","구체 모형은 전자 밀도를 표시하지 않습니다."),
    lesson("isomer","에탄올과 다이메틸 에터","화학",4,"보충","library","C2H6O","같은 분자식의 검색 결과에서 두 구조와 작용기를 비교하세요.","산소 양옆에 결합한 원소는 어떻게 다릅니까?","에탄올은 O–H, 에터는 C–O–C 연결을 가집니다.","표시된 후보는 검색 상한 안의 결과이며 전체 이성질체 목록이 아닙니다."),
    lesson("groups","작용기로 물질 읽기","화학",4,"12반응03-01","library","에탄올","에탄올의 작용기를 확인한 뒤 아세트산을 검색해 비교하세요.","두 분자에 모두 산소가 있는데 분류가 다른 이유는 무엇인가요?","분류에는 산소의 개수와 주변 원자의 결합 방식이 함께 쓰입니다.","패턴 탐지는 실제 반응성의 측정값이 아닙니다."),
    lesson("alkanes","뷰테인의 구조 이성질체","화학",3,"보충","isomers","4","탄소 4개인 사슬형 알케인의 연결 구조를 비교하세요.","결합을 회전하는 것만으로 두 구조를 서로 바꿀 수 있나요?","가지가 있는 구조와 곧은 사슬은 연결 순서가 다릅니다.","이 열거는 포화 비고리 탄화수소 C1~C6에 한정됩니다."),
    lesson("balance","물 생성 반응의 계수","화학 반응",3,"12화학01-03","preset","water-formation","수소·산소·물의 계수를 바꾸고 양쪽 원자 수를 비교하세요.","가장 작은 양의 정수비는 얼마입니까?","수소, 산소, 물의 계수비는 2:1:2입니다.","보존 확인만으로 반응 조건을 결정할 수 없습니다."),
    lesson("yield","어느 반응물이 먼저 소모될까","화학 반응",4,"12화학01-03 · 보충","preset","water-formation","수소 3 mol과 산소 1 mol로 이론량을 구한 뒤 산소를 늘려 보세요.","처음에 남는 물질과 양은 무엇인가요?","산소가 한계 반응물이며 물 2 mol이 생성되고 수소 1 mol이 남습니다.","완전 반응 가정에 따른 예측량입니다."),
    lesson("neutral","산과 염기의 중화","화학 반응",4,"12화학04-03","preset","neutralization","산과 염기의 초기 몰수를 다르게 넣고 남는 양을 확인하세요.","언제 두 반응물이 함께 소모됩니까?","이 1:1 예에서는 두 용질의 몰수가 같을 때입니다.","용액의 최종 pH나 온도를 계산하는 모형은 아닙니다."),
    lesson("gas","기체의 양과 부피","화학 반응",4,"12물에01-01 · 12역학02-02","preset","carbonate-decomposition","이산화 탄소의 온도를 고정하고 압력을 반으로 낮추세요.","몰수와 부피 중 어느 값이 바뀌나요?","PV=nRT에서 같은 양의 기체 부피는 압력에 반비례합니다.","기체 간 상호작용과 응축을 생략합니다."),
    lesson("rate","농도 곡선에서 반감기 읽기","화학 반응",4,"12물에04-01·02","preset","ideal-ab","비가역 1차 모형에서 초기 농도만 두 배로 바꿔 두 곡선을 비교하세요.","반으로 줄어드는 시간도 두 배가 되나요?","속도 상수가 같으면 반감기 ln(2)/k는 그대로입니다.","일반 반응의 반응 차수는 실험 자료로 정합니다."),
    lesson("temperature","온도와 반응 속도","화학 반응",5,"12물에04-03·04","preset","ideal-ab","온도 보정을 켜고 양의 활성화 에너지에서 두 온도의 반감기를 비교하세요.","온도를 올리면 속도 상수는 어떻게 변하나요?","양의 활성화 에너지인 이 모형에서 높은 온도는 더 큰 속도 상수를 줍니다.","활성화 에너지와 기준 속도는 예시 입력입니다."),
    lesson("equilibrium","양방향 반응의 동적 평형","화학 반응",5,"12화학03-01","preset","ideal-ab","가역 모형을 선택하고 B가 많은 상태에서 출발해 양방향 속도를 비교하세요.","평형에서 두 농도와 두 속도 중 무엇이 같아지나요?","평형에서는 정반응과 역반응의 속도가 같아집니다.","일정한 부피에서 A와 B가 1:1로 전환된다고 가정합니다."),
    lesson("intermediate","중간체가 나타나는 시간","화학 반응",6,"심화","mechanism","sequential","A → I → P에서 두 속도 상수의 비를 바꾸고 I 곡선을 비교하세요.","I가 먼저 늘다가 줄어드는 이유는 무엇인가요?","I의 생성 속도와 소모 속도의 대소 관계가 바뀝니다.","교실용 연속 1차 모형입니다.",true),
    lesson("conformers","뷰테인의 배치와 에너지","화학",6,"심화","molecule","CCCC","프로 모드에서 앙상블을 생성하고 상대 에너지와 두 배치의 RMSD를 비교하세요.","가장 낮은 표본 에너지가 전역 최솟값을 보장할까요?","랭킹은 같은 분자와 힘장의 유한 표본 안에서만 유효합니다.","용매와 엔트로피를 포함한 자유 에너지가 아닙니다.",true),
    lesson("isotopes","탄소의 동위원소","원자핵",3,"보충","nuclide","C","탄소-12와 탄소-14의 양성자 수와 중성자 수를 비교하세요.","어느 수가 원소의 정체성을 결정하나요?","둘 다 양성자 6개이며 중성자는 각각 6개와 8개입니다.","핵자 배치는 개념도입니다."),
    lesson("decay","탄소-14의 반감기","원자핵",4,"12지구02-01 · 보충","decay","C-14","관찰 기간을 반감기의 1배와 2배로 두고 남은 비율을 비교하세요.","처음 양이 달라도 한 번의 반감기 뒤 비율은 같나요?","닫힌 집단에서 기대 잔존 비율은 1/2, 1/4로 줄어듭니다.","개별 핵의 붕괴 시각을 맞힐 수는 없습니다."),
    lesson("random-decay","같은 반감기, 다른 시행","원자핵",5,"심화","decay","C-14","무작위 모형에서 서로 다른 시드의 표본을 기대 곡선과 비교하세요.","작은 표본에서 매번 정확히 반이 남습니까?","시행마다 다르며 많은 핵의 평균이 기대 곡선에 접근합니다.","닫힌 독립 핵 집단을 가정합니다.",true),
    lesson("binding","헬륨 핵의 질량 결손","원자핵",5,"심화","nuclide","He-4","중성 원자 질량과 핵질량을 구별하고 핵자당 결합 에너지를 읽으세요.","전자 질량을 빼는 이유는 무엇인가요?","맨핵과 자유 핵자를 같은 기준으로 비교해야 합니다.","전자 결합 에너지에는 근사가 들어갑니다.",true),
    lesson("sun","별에서 수소가 헬륨으로","원자핵",4,"10통과2-02-04","nuclide","H-1","핵반응 실험에서 별의 pp 연쇄를 단계별로 선택하고 처음과 끝의 보존량을 확인하세요.","첫 단계에서 양전자와 중성미자가 왜 표시되나요?","약한 상호작용이 양성자 하나를 중성자로 바꾸는 데 관여합니다.","Q값만으로 별 내부의 반응 확률을 알 수 없습니다."),
    lesson("chain","규소-32의 붕괴 사슬","원자핵",6,"심화","chain","Si-32","사슬 모형에서 규소-32 예를 고르고 인-32와 황-32의 변화를 확인하세요.","딸핵이 다시 붕괴하면 그 양은 항상 증가할까요?","생성과 소모 속도가 모두 딸핵의 양을 결정합니다.","방출된 전자는 핵 수 곡선에 포함되지 않습니다.",true),
    lesson("leptons","전자와 뮤온 비교","입자물리",4,"심화","particle","e","전자를 비교 기준으로 고정하고 뮤온과 반입자를 선택하세요.","전하, 스핀, 질량 중 어느 값이 같나요?","전자와 음의 뮤온은 전하와 스핀이 같고 질량은 다릅니다.","도감은 PDG의 고정된 평가판을 사용합니다.",true),
    lesson("quarks","양성자와 중성자의 쿼크","입자물리",4,"심화","particle","p","양성자와 중성자의 원자가 쿼크 전하를 각각 더하세요.","u 하나가 d로 달라지면 총전하는 얼마나 바뀌나요?","uud는 +1e, udd는 0입니다.","원자가 도식에는 글루온과 바다 쿼크가 생략됩니다.",true),
    lesson("beta","베타 붕괴의 가상 W","입자물리",5,"심화","diagram","beta","내부 W 선과 두 꼭짓점을 눌러 입자 성질과 전하 보존을 읽으세요.","내부선이 독립된 실제 W의 방출을 뜻할까요?","이 저에너지 과정에서 W는 가상 교환선입니다.","도표는 전이 진폭의 기여를 나타내며 입자 경로 사진이 아닙니다.",true)
]

// Title, route, prefilled value, explicit mode requirement and search aliases.
var tools = [
    ["분자 편집","editor","",false,"구조 자동 정렬 2D 3D 결합각 거리 측정 회전"],
    ["SMILES 입력","smiles","",false,"문자열 분석 분자식"],
    ["화학 반응 실험","reaction","",false,"균형 계수 보존 한계 반응물 수율 양론 속도 평형"],
    ["물질 탐색","library","",false,"화합물 검색 작용기 PubChem"],
    ["구조 이성질체","isomers","4",false,"알케인 사슬 가지 연결"],
    ["동위원소와 핵종","nuclide","C-14",false,"핵도표 질량수 중성자 양성자 핵질량"],
    ["반감기 곡선","decay","C-14",false,"방사성 붕괴 그래프"],
    ["배치 앙상블","ensemble","",true,"conformer RMSD 힘장 에너지"],
    ["다중 시드 표본","sampling","",true,"클러스터 Boltzmann 볼츠만 분포"],
    ["구조 진단","assessment","",true,"원자가 계산 가능성 변형"],
    ["연속 반응 단계","mechanism","sequential",true,"중간체 모형"],
    ["붕괴 사슬","chain","Si-32",true,"규소 인 딸핵 연쇄"],
    ["표준 모형 입자 도감","particle","e",true,"쿼크 렙톤 보손 반입자"],
    ["베타 붕괴 도표","diagram","beta",true,"파인만 가상 W 꼭짓점"],
    ["내 프로젝트","projects","",false,"저장 열기 최근 파일"],
    ["환경 설정","settings","",false,"테마 글자 대비 기본 프로 설정"]
]

var articles = [
    ["smiles","SMILES","분자 입력","원소 기호와 결합 기호로 원자 연결을 기록합니다. 예를 들어 CCO를 SMILES 입력에 넣고 분석하면 에탄올의 분자식을 볼 수 있습니다. RDKit이 해석하며 이 문자열만으로 실제 3D 좌표는 정해지지 않습니다."],
    ["charge","형식 전하","분자 편집","결합 전자쌍을 두 원자에 똑같이 나누어 계산한 장부상의 전하입니다. 편집기에서 원자를 선택하고 전하 도구를 적용하세요. 분자의 총전하는 각 원자의 형식 전하의 합입니다. 부분 전하는 다른 물리량입니다."],
    ["stereo","입체화학","분자 편집","결합 연결이 같아도 원자의 공간 배치가 다를 수 있습니다. 굵은 쐐기와 빗금 쐐기는 각각 관찰자 쪽과 뒤쪽 결합을 나타냅니다. 자동 정렬은 지원되는 배치를 보존할 수 있을 때 적용됩니다."],
    ["cleanup","구조 자동 정렬","분자 편집","구조 자동 정렬을 누르면 RDKit이 2D 좌표를 다시 배치합니다. 선택 영역 정렬은 바깥 원자를 고정합니다. 경계가 겹치거나 입체화학을 유지하기 어려우면 전체 정렬을 시도하세요. 실행 취소로 돌아갈 수 있습니다."],
    ["rmsd","RMSD","배치 비교","같은 분자의 서로 대응하는 무거운 원자를 최적으로 겹친 뒤 거리 제곱의 평균에 제곱근을 취합니다. 단위는 Å입니다. 기준 배치를 바꾸면 상대 RMSD도 바뀔 수 있습니다."],
    ["field","힘장과 에너지","3D 구조","MMFF94 또는 UFF는 결합과 원자 사이 상호작용에 경험적 매개변수를 사용합니다. 에너지는 kcal/mol입니다. 같은 분자와 같은 힘장 안에서 비교하세요. 수렴은 국소적인 계산 결과이며 실험적 안정성은 별도 자료가 필요합니다."],
    ["conformer","분자 배치와 앙상블","3D 구조","같은 연결성을 가진 분자도 단일 결합 회전 등으로 여러 공간 배치를 취합니다. RDKit ETKDG는 후보 좌표를 만듭니다. 표본 수, 가지치기, 시드에 따라 결과가 달라지며 유한한 탐색은 전역 최솟값을 보장하지 않습니다."],
    ["limiting","한계 반응물","반응량","균형식에서 각 반응물의 초기 몰수를 그 계수로 나누세요. 가장 작은 값이 반응 진행량(mol)이며 동률이면 둘 다 한계 반응물입니다. 이론적 생성량은 이 값과 생성물 계수의 곱입니다."],
    ["activation","활성화 에너지","반응 속도","활성화 에너지는 반응 속도가 온도에 얼마나 민감한지 해석하는 양입니다. 기준 온도와 속도 상수가 있을 때 ln(k/k₀)=−Eₐ/R·(1/T−1/T₀)를 사용합니다. 절대온도 K와 일치하는 에너지 단위가 필요합니다. 예시값은 수업용입니다."],
    ["equilibrium","동적 평형과 평형 상수","화학 반응","가역 A ⇌ B에서 정반응과 역반응 속도가 같아지면 농도는 일정합니다. 두 방향이 모두 1차인 닫힌 모형에서 [B]/[A]=k정/k역입니다. 양쪽 농도가 서로 같을 필요는 없습니다."],
    ["half","반감기","반응·원자핵","독립적인 핵의 붕괴 모형에서는 N(t)=N₀·2^(−t/T½)입니다. 시간과 반감기의 단위를 맞추세요. 단일 핵의 붕괴 시각을 예측할 수는 없습니다. 비가역 1차 화학 반응도 반감기 ln(2)/k를 갖습니다."],
    ["binding","핵 결합 에너지","원자핵","자유 핵자와 결합한 핵의 질량 차이에 c²를 곱합니다. 총량은 MeV, 핵자당 값은 MeV/핵자입니다. NUBASE의 평가 질량과 질량 상수를 쓰며 전자 질량과 전자 결합 보정의 기준을 확인하세요."],
    ["isomer","핵이성질체","원자핵","같은 양성자 수와 질량수를 가진 핵에도 서로 다른 들뜬 상태가 있습니다. 평가표에서 별도로 등재한 상태는 바닥상태와 반감기·붕괴 방식이 다를 수 있습니다."],
    ["quark","쿼크","입자물리","양성자의 원자가 쿼크는 uud, 중성자는 udd입니다. 전하는 u가 +2/3 e, d가 −1/3 e입니다. 실제 강입자 내부에는 글루온과 바다 쿼크도 있습니다."],
    ["virtual","가상 입자","입자물리","상호작용을 계산하는 도표의 내부선입니다. 입사·방출 입자처럼 독립적으로 검출되는 것으로 해석하지 않습니다. 중성자 베타 붕괴 도표에서 내부 W선을 선택해 보세요."],
    ["diagram","파인만 도표","입자물리","외부선은 준비하거나 관측한 입자, 꼭짓점은 상호작용을 나타냅니다. 도표는 진폭 계산의 한 기여입니다. 선 모양을 시간에 따른 실제 검출 경로로 읽지 마세요."],
    ["keys","키보드 단축키","사용법","Ctrl+K 전체 검색 · F1 도움말 · Ctrl+S 프로젝트 저장. 검색어를 입력한 뒤 위·아래 화살표로 항목을 선택하고 Enter로 엽니다. Escape는 열린 학습 창을 닫습니다."],
    ["bad-graph","분석이 거부된 구조","문제 해결","결합 차수와 형식 전하, 불완전한 방향족 고리를 확인하세요. 원자가 규칙을 통과해도 특정 원소에 힘장 매개변수가 없거나 좌표 생성을 실패할 수 있습니다. 2D 구조를 유지한 채 오류 내용을 확인하세요."],
    ["worker","과학 계산 엔진이 시작되지 않음","문제 해결","압축을 모두 풀고 배포 폴더 안의 실행 파일을 시작하세요. 동봉된 worker 폴더가 함께 있어야 합니다. 개발 환경에서는 프로젝트의 RDKit 지원 Python과 CHEMLAB_PYTHON 경로를 확인하세요."],
    ["missing","과학 자료가 비어 있음","문제 해결","평가된 값이 없거나 모형 적용 대상이 아닐 수 있습니다. 정확히 알려지지 않은 질량, 수명 또는 분기를 0으로 해석할 수 없습니다. 핵종 표시의 부등호와 추정 표시를 함께 확인하세요."],
    ["graphics","3D 화면이 열리지 않음","문제 해결","Qt Quick 3D를 포함한 배포판인지 확인하세요. 실제 Windows 그래픽 드라이버를 확인하고 앱을 다시 실행하세요. 2D 편집과 분자식 분석은 따로 사용할 수 있습니다."],
    ["project","프로젝트를 열 수 없음","문제 해결","지원하지 않는 스키마, 손상된 파일, 읽기 권한을 확인하세요. 원본을 보관하고 호환되는 버전에서 여세요. 원 프로젝트가 열려 있는 동안 저장할 때는 파일 이름을 확인하세요."],
    ["network","온라인 물질 검색 오류","문제 해결","PubChem 검색은 연결과 응답을 필요로 합니다. 인터넷 연결이 없는 경우 내장 자료로 전환합니다. 서비스 오류나 요청 한도가 표시되면 잠시 뒤 다시 시도하세요. 출처와 조회 상태를 보고 계산값과 수록된 관측값을 구분하세요."]
]

function norm(x) {
    return String(x || "").normalize("NFKC").toLowerCase().replace(/[‐‑–−]/g,"-").trim()
}

function result(title,category,target,value,pro) {
    return {title:title,category:category,target:target,value:value,pro:!!pro}
}

export function findLesson(id) { return lessons.find(l=>l.id===id) }

export function article(id) {
    const a=articles.find(r=>r[0]===id)

    return a ? {title:a[1],body:a[3]} : null
}

export function gallery(q,subject) {
    const needle=norm(q)

    const rows = []

    for (const l of lessons) {
        if (subject && subject !== "전체" && l.subject !== subject) continue

        const terms = [l.title,l.subject,l.task,l.standard,l.question].join(" ")

        if (norm(terms).includes(needle))
            rows.push(result(l.title,l.subject+" · "+l.minutes+"분","lesson",l.id,l.pro))
    }

    return rows
}

export function helpRows(q) {
    const needle=norm(q)

    const rows = []

    for (const a of articles) {
        if (norm(a.join(" ")).includes(needle)) rows.push(result(a[1],a[2],"article",a[0],false))
    }

    return rows
}

export function search(q) {
    const needle=norm(q)
    const matches=[]

    function consider(row,aliases) {
        const title=norm(row.title), value=norm(row.value), keys=norm(aliases)

        const rank=title===needle || value===needle ? 0 :
             title.startsWith(needle) || keys.split(/[ |]/).includes(needle) ? 1 :
             (title+" "+value+" "+keys).includes(needle) ? 2 : 3

        if (rank<3) matches.push({row:row,rank:rank})
    }

    for (const t of tools) consider(result(t[0],"기능",t[1],t[2],t[3]),t[4])

    if (!needle) return matches.map(m=>m.row)

    for (const l of lessons) consider(result(l.title,"학습 실험","lesson",l.id,l.pro),l.subject+" "+l.standard)

    for (const a of articles) consider(result(a[1],"도움말","article",a[0],false),a[2])

    for (const e of Index.entities) consider(result(e[0],e[1],e[2],e[3],e[4]),e[5])
    const query=needle.replace(/\s/g,"")

    for (const e of Index.entities) {
        if (e[1]!=="원소") continue
        const symbol=e[3], ko=norm(e[0].split(" ")[0]), en=norm(e[5].split(" ")[0])
        let suffix=null

        for (const name of [ko,en,norm(symbol)]) {
            if (query.startsWith(name) && /^-?\d+[a-z0-9]*$/.test(query.slice(name.length))) {
                suffix=query.slice(name.length).replace(/^-/,"");break
            }
        }

        const leading=query.match(/^(\d+)([a-z]+)$/)

        if (leading && leading[2]===norm(symbol)) suffix=leading[1]

        if (suffix===null) continue
        const prefix=norm(symbol+"-"+suffix)

        for (const id of Index.states[symbol] || []) {
            const key=norm(id)

            if (key.startsWith(prefix)) matches.push({row:result(id,"핵종","nuclide",id,false),rank:key===prefix ? -1 : 2})
        }
    }

    matches.sort((a,b)=>a.rank-b.rank)
    const rows=matches.slice(0,39).map(m=>m.row)
    const term=String(q).trim()

    if (term.length<=256) rows.push(result("PubChem에서 ‘"+term+"’ 검색","물질 검색","library",term,false))

    return rows
}
