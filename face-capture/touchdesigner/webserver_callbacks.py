# Alternativ utan Node-brygga: låt webbläsaren ansluta direkt till TouchDesigner.
#
# 1. Lägg till en Web Server DAT (port 9980) och en tom Table DAT med namnet "face_values".
# 2. Klistra in den här filen som Web Server DAT:ens callbacks-DAT.
# 3. Lägg en DAT to CHOP efter face_values:
#      Output = Channel per Row, First Column is = Names, First Row is = Values
# 4. I Face Capture-appen: sätt adressen till ws://localhost:9980 och klicka på "Anslut".

import json


def onWebSocketReceiveText(webServerDAT, client, data):
	try:
		msg = json.loads(data)
	except Exception:
		return
	if msg.get('type') != 'frame':
		return
	ch = msg.get('ch', {})
	table = op('face_values')
	if table is None:
		return
	if table.numRows != len(ch):
		table.clear()
		for k in ch:
			table.appendRow([k, 0])
	for i, (k, v) in enumerate(ch.items()):
		table[i, 0] = k
		table[i, 1] = v
	return


def onWebSocketOpen(webServerDAT, client, uri):
	debug('Face Capture ansluten:', client)
	return


def onWebSocketClose(webServerDAT, client):
	return


def onWebSocketReceiveBinary(webServerDAT, client, data):
	return


def onWebSocketReceivePing(webServerDAT, client, data):
	webServerDAT.webSocketSendPong(client, data=data)
	return


def onWebSocketReceivePong(webServerDAT, client, data):
	return


def onHTTPRequest(webServerDAT, request, response):
	response['statusCode'] = 200
	response['statusReason'] = 'OK'
	response['data'] = 'Face Capture-mottagare'
	return response


def onServerStart(webServerDAT):
	return


def onServerStop(webServerDAT):
	return
