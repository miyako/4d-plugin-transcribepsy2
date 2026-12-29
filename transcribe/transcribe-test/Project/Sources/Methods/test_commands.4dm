//%attributes = {"invisible":true}
//No model is needed for these checks
var $info; $result; $options : Object
var $log : Collection
var $audio : Blob
var $model : Integer

$info:=Transcribe Get info
ASSERT:C1129($info.version#"")
ASSERT:C1129($info.audioFormats.length=3)

$model:=Transcribe Load model("no-such-model.gguf")
ASSERT:C1129($model=0)
$model:=Transcribe Load model("no-such-model.gguf"; New object:C1471("threads"; "two"))
ASSERT:C1129($model=0)

$result:=Transcribe File(999; "no-such-file.wav")
ASSERT:C1129($result.success=False:C215)
ASSERT:C1129($result.error.code=Transcribe invalid handle)

$result:=Transcribe Data(999; $audio)
ASSERT:C1129($result.error.code=Transcribe invalid handle)

$options:=New object:C1471("sampleRate"; 16000)
$result:=Transcribe PCM(999; $audio; $options)
ASSERT:C1129($result.error.code=Transcribe invalid handle)

$result:=Transcribe Get model info(999)
ASSERT:C1129($result.error.code=Transcribe invalid handle)

$result:=Transcribe Check model("no-such-model.gguf")
ASSERT:C1129($result.error.code=Transcribe model load failed)

Transcribe ABORT(999)
Transcribe UNLOAD MODEL(999)

$log:=Transcribe Get log
ASSERT:C1129($log.length>0)
