//%attributes = {"invisible":true}
//Runs when the native tests have downloaded the model into the build folder
var $folder : 4D:C1709.Folder
var $model; $audio : 4D:C1709.File
var $handle : Integer
var $result; $options : Object
var $data : Blob

$folder:=Folder:C1567(Folder:C1567(fk database folder:K87:14).platformPath; fk platform path:K87:2).parent.folder("build").folder("test-data")
$model:=$folder.file("model.gguf")
$audio:=$folder.file("jfk.wav")

If ($model.exists)
	
	LOG EVENT:C667(Into system standard outputs:K38:9; "inference tests: running\n"; Information message:K38:1)
	
	$options:=New object:C1471("backend"; Transcribe backend cpu)
	$handle:=Transcribe Load model($model.platformPath; $options)
	ASSERT:C1129($handle>0)
	
	$result:=Transcribe Get model info($handle)
	ASSERT:C1129($result.modelType="tdt")
	ASSERT:C1129($result.backend="cpu")
	
	$options:=New object:C1471("onProgress"; "test_progress"; "segments"; True:C214)
	$result:=Transcribe File($handle; $audio.platformPath; $options)
	ASSERT:C1129($result.success; JSON Stringify:C1217($result))
	ASSERT:C1129(Position:C15("country"; $result.text)>0; $result.text)
	ASSERT:C1129($result.segments.length>0)
	
	$data:=$audio.getContent()
	$result:=Transcribe Data($handle; $data)
	ASSERT:C1129(Position:C15("country"; $result.text)>0; $result.text)
	
	Transcribe UNLOAD MODEL($handle)
	$result:=Transcribe Get model info($handle)
	ASSERT:C1129($result.error.code=Transcribe invalid handle)
	
End if 
